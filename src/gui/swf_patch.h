// Small SWF toolkit for patching the pub games' Flash movies
// (data/pubgames/<game>/game.swf, SWF 8 / ActionScript 2, played by Scaleform GFx 2.1).
//
// Pure byte work with no guest or file access, so tests/native/test_swf_patch.cpp can
// build it on its own. It works on an uncompressed ("FWS") movie; inflating a "CWS"
// movie is the caller's job (src/gui/pubgame_movies.cpp, zlib-ng).
//
// What is here:
//   - Movie: the header (stage rect, frame rate) and the top-level tag list.
//   - Tag parsing for sprites (DefineSprite), placements (PlaceObject2), frame labels,
//     character ids and bounds (shapes, text, sprites through their placements).
//   - Builders for a bitmap (DefineBitsLossless2), a shape filled with it
//     (DefineShape3), an empty sprite and a DoAction tag.
//   - As2Writer: an ActionScript 2 bytecode emitter (push, member access, calls,
//     defineFunction2, labels for if/jump) for the script the patcher adds.
//
// References: the SWF file format specification, version 10 (tag layouts, RECT,
// MATRIX, SHAPEWITHSTYLE, ACTIONRECORD), and tools/swf_as2_dump.py, which
// disassembles what this writes.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace fable2::swf {

// ---------------------------------------------------------------------------
// Bits
// ---------------------------------------------------------------------------

class BitReader {
 public:
  BitReader(const uint8_t* data, size_t size, size_t pos = 0) : d_(data), n_(size), byte_(pos) {}
  uint32_t U(int bits) {
    uint32_t v = 0;
    for (int i = 0; i < bits; ++i) {
      if (byte_ >= n_) {
        ok_ = false;
        return 0;
      }
      v = (v << 1) | ((d_[byte_] >> (7 - bit_)) & 1u);
      if (++bit_ == 8) {
        bit_ = 0;
        ++byte_;
      }
    }
    return v;
  }
  int32_t S(int bits) {
    if (bits == 0) return 0;
    uint32_t v = U(bits);
    if (v & (1u << (bits - 1))) v |= ~((1u << bits) - 1u);  // sign-extend
    return static_cast<int32_t>(v);
  }
  // Byte offset just past what was read (rounded up to a whole byte).
  size_t End() const { return bit_ ? byte_ + 1 : byte_; }
  bool ok() const { return ok_; }

 private:
  const uint8_t* d_;
  size_t n_;
  size_t byte_;
  int bit_ = 0;
  bool ok_ = true;
};

class BitWriter {
 public:
  void U(uint32_t value, int bits) {
    for (int i = bits - 1; i >= 0; --i) {
      if (bit_ == 0) out_.push_back(0);
      if ((value >> i) & 1u) out_.back() |= static_cast<uint8_t>(0x80u >> bit_);
      bit_ = (bit_ + 1) & 7;
    }
  }
  void S(int32_t value, int bits) { U(static_cast<uint32_t>(value) & (bits >= 32 ? ~0u : ((1u << bits) - 1u)), bits); }
  std::vector<uint8_t> Take() {
    bit_ = 0;
    return std::move(out_);
  }

 private:
  std::vector<uint8_t> out_;
  int bit_ = 0;
};

// Bits needed to hold `v` as a signed field (at least 1).
inline int SignedBits(int32_t v) {
  int bits = 1;
  while (bits < 32) {
    const int32_t lo = -(int32_t(1) << (bits - 1));
    const int32_t hi = (int32_t(1) << (bits - 1)) - 1;
    if (v >= lo && v <= hi) break;
    ++bits;
  }
  return bits;
}

// ---------------------------------------------------------------------------
// RECT and MATRIX (twips)
// ---------------------------------------------------------------------------

struct Rect {
  int32_t xmin = 0, xmax = 0, ymin = 0, ymax = 0;
  bool empty() const { return xmax <= xmin || ymax <= ymin; }
  int32_t width() const { return xmax - xmin; }
  int32_t height() const { return ymax - ymin; }
  void Unite(const Rect& r) {
    if (r.empty()) return;
    if (empty()) {
      *this = r;
      return;
    }
    xmin = std::min(xmin, r.xmin);
    ymin = std::min(ymin, r.ymin);
    xmax = std::max(xmax, r.xmax);
    ymax = std::max(ymax, r.ymax);
  }
};

inline Rect ReadRect(BitReader& br) {
  const int n = static_cast<int>(br.U(5));
  Rect r;
  r.xmin = br.S(n);
  r.xmax = br.S(n);
  r.ymin = br.S(n);
  r.ymax = br.S(n);
  return r;
}

inline void WriteRect(BitWriter& bw, const Rect& r) {
  int n = 1;
  for (int32_t v : {r.xmin, r.xmax, r.ymin, r.ymax}) n = std::max(n, SignedBits(v));
  bw.U(static_cast<uint32_t>(n), 5);
  bw.S(r.xmin, n);
  bw.S(r.xmax, n);
  bw.S(r.ymin, n);
  bw.S(r.ymax, n);
}

inline std::vector<uint8_t> EncodeRect(const Rect& r) {
  BitWriter bw;
  WriteRect(bw, r);
  return bw.Take();
}

// x' = a*x + c*y + tx, y' = b*x + d*y + ty (a,b,c,d as doubles; t in twips).
struct Matrix {
  double a = 1, b = 0, c = 0, d = 1;
  double tx = 0, ty = 0;
  Matrix operator*(const Matrix& m) const {  // this applied after m
    Matrix r;
    r.a = a * m.a + c * m.b;
    r.b = b * m.a + d * m.b;
    r.c = a * m.c + c * m.d;
    r.d = b * m.c + d * m.d;
    r.tx = a * m.tx + c * m.ty + tx;
    r.ty = b * m.tx + d * m.ty + ty;
    return r;
  }
  std::optional<Matrix> Inverse() const {
    const double det = a * d - b * c;
    if (std::fabs(det) < 1e-12) return std::nullopt;
    Matrix r;
    r.a = d / det;
    r.b = -b / det;
    r.c = -c / det;
    r.d = a / det;
    r.tx = -(r.a * tx + r.c * ty);
    r.ty = -(r.b * tx + r.d * ty);
    return r;
  }
  Rect Apply(const Rect& in) const {
    if (in.empty()) return in;
    const double xs[2] = {double(in.xmin), double(in.xmax)};
    const double ys[2] = {double(in.ymin), double(in.ymax)};
    double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
    for (double x : xs) {
      for (double y : ys) {
        const double px = a * x + c * y + tx;
        const double py = b * x + d * y + ty;
        x0 = std::min(x0, px);
        x1 = std::max(x1, px);
        y0 = std::min(y0, py);
        y1 = std::max(y1, py);
      }
    }
    Rect r;
    r.xmin = static_cast<int32_t>(std::floor(x0));
    r.ymin = static_cast<int32_t>(std::floor(y0));
    r.xmax = static_cast<int32_t>(std::ceil(x1));
    r.ymax = static_cast<int32_t>(std::ceil(y1));
    return r;
  }
};

inline Matrix ReadMatrix(BitReader& br) {
  Matrix m;
  if (br.U(1)) {  // HasScale
    const int n = static_cast<int>(br.U(5));
    m.a = br.S(n) / 65536.0;
    m.d = br.S(n) / 65536.0;
  }
  if (br.U(1)) {  // HasRotate
    const int n = static_cast<int>(br.U(5));
    m.b = br.S(n) / 65536.0;
    m.c = br.S(n) / 65536.0;
  }
  const int n = static_cast<int>(br.U(5));
  m.tx = br.S(n);
  m.ty = br.S(n);
  return m;
}

inline void WriteMatrix(BitWriter& bw, const Matrix& m) {
  auto fixed = [](double v) { return static_cast<int32_t>(std::lround(v * 65536.0)); };
  const bool scale = m.a != 1.0 || m.d != 1.0;
  bw.U(scale ? 1 : 0, 1);
  if (scale) {
    const int32_t sa = fixed(m.a), sd = fixed(m.d);
    const int n = std::max(SignedBits(sa), SignedBits(sd));
    bw.U(static_cast<uint32_t>(n), 5);
    bw.S(sa, n);
    bw.S(sd, n);
  }
  const bool rot = m.b != 0.0 || m.c != 0.0;
  bw.U(rot ? 1 : 0, 1);
  if (rot) {
    const int32_t rb = fixed(m.b), rc = fixed(m.c);
    const int n = std::max(SignedBits(rb), SignedBits(rc));
    bw.U(static_cast<uint32_t>(n), 5);
    bw.S(rb, n);
    bw.S(rc, n);
  }
  const int32_t tx = static_cast<int32_t>(std::lround(m.tx));
  const int32_t ty = static_cast<int32_t>(std::lround(m.ty));
  const int n = (tx == 0 && ty == 0) ? 0 : std::max(SignedBits(tx), SignedBits(ty));
  bw.U(static_cast<uint32_t>(n), 5);
  bw.S(tx, n);
  bw.S(ty, n);
}

// ---------------------------------------------------------------------------
// Tags
// ---------------------------------------------------------------------------

enum TagCode : uint16_t {
  kEnd = 0,
  kShowFrame = 1,
  kDefineShape = 2,
  kPlaceObject = 4,
  kRemoveObject = 5,
  kDefineBits = 6,
  kDefineButton = 7,
  kDefineText = 11,
  kDoAction = 12,
  kDefineBitsLossless = 20,
  kDefineBitsJPEG2 = 21,
  kDefineShape2 = 22,
  kPlaceObject2 = 26,
  kRemoveObject2 = 28,
  kDefineShape3 = 32,
  kDefineText2 = 33,
  kDefineButton2 = 34,
  kDefineBitsJPEG3 = 35,
  kDefineBitsLossless2 = 36,
  kDefineEditText = 37,
  kDefineSprite = 39,
  kFrameLabel = 43,
  kDefineMorphShape = 46,
  kDefineFont2 = 48,
  kExportAssets = 56,
  kDoInitAction = 59,
  kPlaceObject3 = 70,
  kDefineFont3 = 75,
  kDefineShape4 = 83,
};

struct Tag {
  uint16_t code = 0;
  std::vector<uint8_t> body;
  bool long_header = false;  // written with the 32-bit length even when short (kept as read)
};

inline bool ParseTags(const uint8_t* data, size_t size, size_t pos, std::vector<Tag>& out) {
  while (pos + 2 <= size) {
    uint16_t code_len = static_cast<uint16_t>(data[pos] | (data[pos + 1] << 8));
    pos += 2;
    Tag t;
    t.code = code_len >> 6;
    uint32_t len = code_len & 0x3F;
    if (len == 0x3F) {
      t.long_header = true;
      if (pos + 4 > size) return false;
      len = data[pos] | (data[pos + 1] << 8) | (data[pos + 2] << 16) | (uint32_t(data[pos + 3]) << 24);
      pos += 4;
    }
    if (pos + len > size) return false;
    t.body.assign(data + pos, data + pos + len);
    pos += len;
    const bool end = t.code == kEnd;
    out.push_back(std::move(t));
    if (end) return true;
  }
  return false;  // no End tag
}

// Tags whose length must always use the long form (the spec requires it for
// these bitmap tags even when short; Flash Player and GFx accept both, but
// writing it keeps the output the same as authoring tools).
inline bool AlwaysLong(uint16_t code) {
  return code == kDefineBitsLossless || code == kDefineBitsLossless2 || code == kDefineBits ||
         code == kDefineBitsJPEG2 || code == kDefineBitsJPEG3;
}

inline void AppendTag(std::vector<uint8_t>& out, uint16_t code, const std::vector<uint8_t>& body,
                      bool force_long = false) {
  const size_t len = body.size();
  if (len < 0x3F && !force_long && !AlwaysLong(code)) {
    const uint16_t cl = static_cast<uint16_t>((code << 6) | len);
    out.push_back(cl & 0xFF);
    out.push_back(cl >> 8);
  } else {
    const uint16_t cl = static_cast<uint16_t>((code << 6) | 0x3F);
    out.push_back(cl & 0xFF);
    out.push_back(cl >> 8);
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>((len >> (8 * i)) & 0xFF));
  }
  out.insert(out.end(), body.begin(), body.end());
}

inline std::vector<uint8_t> WriteTags(const std::vector<Tag>& tags) {
  std::vector<uint8_t> out;
  for (const Tag& t : tags) AppendTag(out, t.code, t.body, t.long_header);
  return out;
}

inline uint16_t U16(const std::vector<uint8_t>& b, size_t pos) {
  return pos + 2 <= b.size() ? static_cast<uint16_t>(b[pos] | (b[pos + 1] << 8)) : 0;
}

// The character id a defining tag declares, if it is one.
inline std::optional<uint16_t> DefinedId(const Tag& t) {
  switch (t.code) {
    case kDefineShape: case kDefineShape2: case kDefineShape3: case kDefineShape4:
    case kDefineBits: case kDefineBitsJPEG2: case kDefineBitsJPEG3:
    case kDefineBitsLossless: case kDefineBitsLossless2:
    case kDefineText: case kDefineText2: case kDefineEditText:
    case kDefineSprite: case kDefineMorphShape: case kDefineButton: case kDefineButton2:
    case kDefineFont2: case kDefineFont3:
      if (t.body.size() >= 2) return U16(t.body, 0);
      return std::nullopt;
    default:
      return std::nullopt;
  }
}

// One PlaceObject2 inside a sprite: which frame (1-based), depth, character (0 when
// the placement only moves an existing object) and matrix (identity when absent).
struct Placement {
  int frame = 1;
  uint16_t depth = 0;
  uint16_t character = 0;
  bool has_matrix = false;
  Matrix matrix;
};

inline std::optional<Placement> ParsePlaceObject2(const std::vector<uint8_t>& b) {
  if (b.size() < 3) return std::nullopt;
  Placement p;
  const uint8_t flags = b[0];
  p.depth = U16(b, 1);
  size_t pos = 3;
  if (flags & 0x02) {  // HasCharacter
    p.character = U16(b, pos);
    pos += 2;
  }
  if (flags & 0x04) {  // HasMatrix
    BitReader br(b.data(), b.size(), pos);
    p.matrix = ReadMatrix(br);
    p.has_matrix = true;
    if (!br.ok()) return std::nullopt;
  }
  return p;
}

struct Sprite {
  uint16_t id = 0;
  uint16_t frame_count = 0;
  std::vector<Tag> tags;
  std::map<int, std::string> labels;  // frame (1-based) -> label
  std::vector<Placement> placements;
};

inline std::optional<Sprite> ParseSprite(const Tag& t) {
  if (t.code != kDefineSprite || t.body.size() < 4) return std::nullopt;
  Sprite s;
  s.id = U16(t.body, 0);
  s.frame_count = U16(t.body, 2);
  if (!ParseTags(t.body.data(), t.body.size(), 4, s.tags)) return std::nullopt;
  int frame = 1;
  for (const Tag& inner : s.tags) {
    if (inner.code == kFrameLabel) {
      const auto* p = reinterpret_cast<const char*>(inner.body.data());
      s.labels[frame] = std::string(p, strnlen(p, inner.body.size()));
    } else if (inner.code == kPlaceObject2) {
      if (auto pl = ParsePlaceObject2(inner.body)) {
        pl->frame = frame;
        s.placements.push_back(*pl);
      }
    } else if (inner.code == kShowFrame) {
      ++frame;
    }
  }
  return s;
}

// A sprite with one empty frame: what a character becomes when it must stay
// defined (other tags place it) but draw nothing.
inline Tag EmptySprite(uint16_t id) {
  Tag t;
  t.code = kDefineSprite;
  t.body = {static_cast<uint8_t>(id & 0xFF), static_cast<uint8_t>(id >> 8), 1, 0};
  AppendTag(t.body, kShowFrame, {});
  AppendTag(t.body, kEnd, {});
  return t;
}

// A one-frame sprite showing `shape` at depth 1 with no transform.
inline Tag SpriteOf(uint16_t id, uint16_t shape) {
  Tag t;
  t.code = kDefineSprite;
  t.body = {static_cast<uint8_t>(id & 0xFF), static_cast<uint8_t>(id >> 8), 1, 0};
  // PlaceObject2: HasMatrix | HasCharacter, depth 1, the shape, an identity MATRIX
  // (no scale, no rotate, 0 translate bits: one zero byte).
  AppendTag(t.body, kPlaceObject2,
            {0x06, 1, 0, static_cast<uint8_t>(shape & 0xFF), static_cast<uint8_t>(shape >> 8), 0});
  AppendTag(t.body, kShowFrame, {});
  AppendTag(t.body, kEnd, {});
  return t;
}

// A copy of a defining tag under another id (every defining tag starts with its
// u16 id).
inline Tag CopyWithId(const Tag& t, uint16_t id) {
  Tag c = t;
  if (c.body.size() >= 2) {
    c.body[0] = static_cast<uint8_t>(id & 0xFF);
    c.body[1] = static_cast<uint8_t>(id >> 8);
  }
  return c;
}

// A one-frame sprite placing each (character, instance name) at depths 1, 2, ...
// with no transform, then running `action` (DoAction bytecode without ActionEnd;
// empty for none) in that frame.
inline Tag SpriteOfNamed(uint16_t id, const std::vector<std::pair<uint16_t, std::string>>& parts,
                         const std::vector<uint8_t>& action = {}) {
  Tag t;
  t.code = kDefineSprite;
  t.body = {static_cast<uint8_t>(id & 0xFF), static_cast<uint8_t>(id >> 8), 1, 0};
  uint16_t depth = 1;
  for (const auto& [character, name] : parts) {
    // PlaceObject2: HasName | HasMatrix | HasCharacter, an identity MATRIX (one zero byte).
    std::vector<uint8_t> po = {0x26, static_cast<uint8_t>(depth & 0xFF), static_cast<uint8_t>(depth >> 8),
                               static_cast<uint8_t>(character & 0xFF), static_cast<uint8_t>(character >> 8),
                               0};
    po.insert(po.end(), name.begin(), name.end());
    po.push_back(0);
    AppendTag(t.body, kPlaceObject2, po);
    ++depth;
  }
  if (!action.empty()) {
    std::vector<uint8_t> code = action;
    code.push_back(0);  // ActionEnd
    AppendTag(t.body, kDoAction, code);
  }
  AppendTag(t.body, kShowFrame, {});
  AppendTag(t.body, kEnd, {});
  return t;
}

// ExportAssets for one character, so ActionScript can attachMovie(name, ...) it.
inline Tag ExportTag(uint16_t id, const std::string& name) {
  Tag t;
  t.code = kExportAssets;
  t.body = {1, 0, static_cast<uint8_t>(id & 0xFF), static_cast<uint8_t>(id >> 8)};
  t.body.insert(t.body.end(), name.begin(), name.end());
  t.body.push_back(0);
  return t;
}

// ---------------------------------------------------------------------------
// The movie
// ---------------------------------------------------------------------------

struct Movie {
  uint8_t version = 8;
  Rect stage;                     // twips
  uint16_t frame_rate = 0;        // 8.8 fixed
  uint16_t frame_count = 0;
  std::vector<Tag> tags;

  // Parses an uncompressed "FWS" movie.
  static std::optional<Movie> Parse(const std::vector<uint8_t>& fws) {
    if (fws.size() < 12 || fws[0] != 'F' || fws[1] != 'W' || fws[2] != 'S') return std::nullopt;
    Movie m;
    m.version = fws[3];
    BitReader br(fws.data(), fws.size(), 8);
    m.stage = ReadRect(br);
    size_t pos = br.End();
    if (!br.ok() || pos + 4 > fws.size()) return std::nullopt;
    m.frame_rate = static_cast<uint16_t>(fws[pos] | (fws[pos + 1] << 8));
    m.frame_count = static_cast<uint16_t>(fws[pos + 2] | (fws[pos + 3] << 8));
    pos += 4;
    if (!ParseTags(fws.data(), fws.size(), pos, m.tags)) return std::nullopt;
    return m;
  }

  // Writes an uncompressed "FWS" movie with the header length set to match.
  std::vector<uint8_t> Write() const {
    std::vector<uint8_t> out = {'F', 'W', 'S', version, 0, 0, 0, 0};
    const std::vector<uint8_t> rect = EncodeRect(stage);
    out.insert(out.end(), rect.begin(), rect.end());
    out.push_back(frame_rate & 0xFF);
    out.push_back(frame_rate >> 8);
    out.push_back(frame_count & 0xFF);
    out.push_back(frame_count >> 8);
    const std::vector<uint8_t> body = WriteTags(tags);
    out.insert(out.end(), body.begin(), body.end());
    const uint32_t len = static_cast<uint32_t>(out.size());
    for (int i = 0; i < 4; ++i) out[4 + i] = static_cast<uint8_t>((len >> (8 * i)) & 0xFF);
    return out;
  }

  int IndexOfCharacter(uint16_t id) const {
    for (size_t i = 0; i < tags.size(); ++i) {
      if (auto d = DefinedId(tags[i]); d && *d == id) return static_cast<int>(i);
    }
    return -1;
  }

  uint16_t MaxCharacterId() const {
    uint16_t best = 0;
    for (const Tag& t : tags) {
      if (auto d = DefinedId(t)) best = std::max(best, *d);
    }
    return best;
  }

  // The bounds of a character in its own coordinates (twips): shapes and text from
  // their header, sprites from the union of every placement in every frame.
  // Returns an empty rect for anything else (bitmaps, fonts, sounds).
  Rect Bounds(uint16_t id, int depth_limit = 16) const {
    const int i = IndexOfCharacter(id);
    if (i < 0 || depth_limit <= 0) return {};
    const Tag& t = tags[static_cast<size_t>(i)];
    switch (t.code) {
      case kDefineShape: case kDefineShape2: case kDefineShape3: case kDefineShape4:
      case kDefineText: case kDefineText2: case kDefineEditText:
      case kDefineMorphShape: {
        BitReader br(t.body.data(), t.body.size(), 2);
        return ReadRect(br);
      }
      case kDefineSprite: {
        Rect r;
        if (auto s = ParseSprite(t)) {
          for (const Placement& p : s->placements) {
            if (!p.character) continue;
            r.Unite(p.matrix.Apply(Bounds(p.character, depth_limit - 1)));
          }
        }
        return r;
      }
      default:
        return {};
    }
  }

  // Inserts `tag` just before the first top-level ShowFrame (into frame 1, after
  // everything the movie itself runs there).
  bool InsertIntoFirstFrame(Tag tag) {
    for (size_t i = 0; i < tags.size(); ++i) {
      if (tags[i].code == kShowFrame) {
        tags.insert(tags.begin() + static_cast<std::ptrdiff_t>(i), std::move(tag));
        return true;
      }
    }
    return false;
  }

  // Replaces the tag that defines `id` with `defs` (the last of which must define
  // `id` again; earlier ones may define new helper ids, such as a bitmap).
  bool ReplaceCharacter(uint16_t id, std::vector<Tag> defs) {
    const int i = IndexOfCharacter(id);
    if (i < 0) return false;
    tags.erase(tags.begin() + i);
    tags.insert(tags.begin() + i, std::make_move_iterator(defs.begin()),
                std::make_move_iterator(defs.end()));
    return true;
  }
};

// ---------------------------------------------------------------------------
// Bitmaps and bitmap-filled shapes
// ---------------------------------------------------------------------------

inline uint32_t Adler32(const uint8_t* data, size_t n) {
  uint32_t a = 1, b = 0;
  for (size_t i = 0; i < n; ++i) {
    a = (a + data[i]) % 65521u;
    b = (b + a) % 65521u;
  }
  return (b << 16) | a;
}

// A zlib stream made of stored (uncompressed) deflate blocks. Valid for any
// inflater; used so the patcher needs no compressor. The keycaps are small.
inline std::vector<uint8_t> ZlibStored(const std::vector<uint8_t>& data) {
  std::vector<uint8_t> out = {0x78, 0x01};
  size_t pos = 0;
  do {
    const size_t n = std::min<size_t>(65535, data.size() - pos);
    const bool last = pos + n >= data.size();
    out.push_back(last ? 1 : 0);
    out.push_back(static_cast<uint8_t>(n & 0xFF));
    out.push_back(static_cast<uint8_t>(n >> 8));
    out.push_back(static_cast<uint8_t>(~n & 0xFF));
    out.push_back(static_cast<uint8_t>((~n >> 8) & 0xFF));
    out.insert(out.end(), data.begin() + static_cast<std::ptrdiff_t>(pos),
               data.begin() + static_cast<std::ptrdiff_t>(pos + n));
    pos += n;
  } while (pos < data.size());
  const uint32_t ad = Adler32(data.data(), data.size());
  for (int i = 3; i >= 0; --i) out.push_back(static_cast<uint8_t>((ad >> (8 * i)) & 0xFF));
  return out;
}

// DefineBitsLossless2 from straight-alpha R,G,B,A rows (the format stores
// premultiplied A,R,G,B).
inline Tag BitmapTag(uint16_t id, int width, int height, const std::vector<uint8_t>& rgba) {
  std::vector<uint8_t> argb(static_cast<size_t>(width) * height * 4);
  for (size_t i = 0; i < argb.size() / 4; ++i) {
    const uint8_t r = rgba[i * 4], g = rgba[i * 4 + 1], b = rgba[i * 4 + 2], a = rgba[i * 4 + 3];
    argb[i * 4] = a;
    argb[i * 4 + 1] = static_cast<uint8_t>((r * a + 127) / 255);
    argb[i * 4 + 2] = static_cast<uint8_t>((g * a + 127) / 255);
    argb[i * 4 + 3] = static_cast<uint8_t>((b * a + 127) / 255);
  }
  Tag t;
  t.code = kDefineBitsLossless2;
  t.body = {static_cast<uint8_t>(id & 0xFF), static_cast<uint8_t>(id >> 8), 5,
            static_cast<uint8_t>(width & 0xFF), static_cast<uint8_t>(width >> 8),
            static_cast<uint8_t>(height & 0xFF), static_cast<uint8_t>(height >> 8)};
  const std::vector<uint8_t> z = ZlibStored(argb);
  t.body.insert(t.body.end(), z.begin(), z.end());
  return t;
}

// DefineShape3: a rectangle `r` (twips) filled with bitmap `bitmap_id` (clipped, so
// it doesn't repeat), the bitmap's `px_w` x `px_h` pixels stretched over the rect.
inline Tag BitmapRectShape(uint16_t id, uint16_t bitmap_id, int px_w, int px_h, const Rect& r) {
  BitWriter bw;
  WriteRect(bw, r);
  std::vector<uint8_t> body = {static_cast<uint8_t>(id & 0xFF), static_cast<uint8_t>(id >> 8)};
  std::vector<uint8_t> rect = bw.Take();
  body.insert(body.end(), rect.begin(), rect.end());

  // FILLSTYLEARRAY: one clipped bitmap fill (0x41, smoothed).
  body.push_back(1);
  body.push_back(0x41);
  body.push_back(static_cast<uint8_t>(bitmap_id & 0xFF));
  body.push_back(static_cast<uint8_t>(bitmap_id >> 8));
  Matrix m;
  m.a = double(r.width()) / px_w;   // twips per bitmap pixel
  m.d = double(r.height()) / px_h;
  m.tx = r.xmin;
  m.ty = r.ymin;
  BitWriter mw;
  WriteMatrix(mw, m);
  std::vector<uint8_t> mat = mw.Take();
  body.insert(body.end(), mat.begin(), mat.end());
  body.push_back(0);  // LINESTYLEARRAY: none

  // SHAPERECORDS, NumFillBits = 1, NumLineBits = 0.
  BitWriter sw;
  sw.U(1, 4);
  sw.U(0, 4);
  // StyleChangeRecord: move to (xmin, ymin), FillStyle1 = 1.
  sw.U(0, 1);  // TypeFlag
  sw.U(0, 1);  // StateNewStyles
  sw.U(0, 1);  // StateLineStyle
  sw.U(1, 1);  // StateFillStyle1
  sw.U(0, 1);  // StateFillStyle0
  sw.U(1, 1);  // StateMoveTo
  const int mbits = std::max(SignedBits(r.xmin), SignedBits(r.ymin));
  sw.U(static_cast<uint32_t>(mbits), 5);
  sw.S(r.xmin, mbits);
  sw.S(r.ymin, mbits);
  sw.U(1, 1);  // FillStyle1 index
  // Four straight edges round the rect (clockwise in screen space).
  auto edge = [&sw](int32_t dx, int32_t dy) {
    sw.U(1, 1);  // TypeFlag: edge
    sw.U(1, 1);  // StraightFlag
    const int bits = std::max({SignedBits(dx), SignedBits(dy), 2});
    sw.U(static_cast<uint32_t>(bits - 2), 4);
    if (dx != 0 && dy != 0) {
      sw.U(1, 1);  // GeneralLineFlag
      sw.S(dx, bits);
      sw.S(dy, bits);
    } else {
      sw.U(0, 1);
      sw.U(dx == 0 ? 1 : 0, 1);  // VertLineFlag
      sw.S(dx == 0 ? dy : dx, bits);
    }
  };
  edge(r.width(), 0);
  edge(0, r.height());
  edge(-r.width(), 0);
  edge(0, -r.height());
  sw.U(0, 6);  // EndShapeRecord
  std::vector<uint8_t> recs = sw.Take();
  body.insert(body.end(), recs.begin(), recs.end());

  Tag t;
  t.code = kDefineShape3;
  t.body = std::move(body);
  return t;
}

// The largest rect with the given width:height ratio centred inside `box`.
inline Rect FitAspect(const Rect& box, double ratio) {
  if (box.empty() || ratio <= 0) return box;
  double w = box.width(), h = box.height();
  if (w / h > ratio) w = h * ratio; else h = w / ratio;
  const double cx = (box.xmin + box.xmax) / 2.0, cy = (box.ymin + box.ymax) / 2.0;
  Rect r;
  r.xmin = static_cast<int32_t>(std::lround(cx - w / 2));
  r.xmax = static_cast<int32_t>(std::lround(cx + w / 2));
  r.ymin = static_cast<int32_t>(std::lround(cy - h / 2));
  r.ymax = static_cast<int32_t>(std::lround(cy + h / 2));
  return r;
}

// ---------------------------------------------------------------------------
// ActionScript 2 bytecode
// ---------------------------------------------------------------------------

enum Action : uint8_t {
  kActSubtract = 0x0B,
  kActMultiply = 0x0C,
  kActDivide = 0x0D,
  kActPop = 0x17,
  kActNot = 0x12,
  kActGetVariable = 0x1C,
  kActSetVariable = 0x1D,
  kActReturn = 0x3E,
  kActNewObject = 0x40,
  kActInitArray = 0x42,
  kActInitObject = 0x43,
  kActTypeOf = 0x44,
  kActAdd2 = 0x47,
  kActLess2 = 0x48,
  kActEquals2 = 0x49,
  kActPushDuplicate = 0x4C,
  kActGetMember = 0x4E,
  kActSetMember = 0x4F,
  kActIncrement = 0x50,
  kActDecrement = 0x51,
  kActCallMethod = 0x52,
  kActCallFunction = 0x3D,
  kActEnumerate2 = 0x55,  // pops an object; pushes null, then each property name
  kActBitAnd = 0x60,
  kActBitOr = 0x61,
  kActGreater = 0x67,
  kActStoreRegister = 0x87,
  kActDefineFunction2 = 0x8E,
  kActPush = 0x96,
  kActJump = 0x99,
  kActIf = 0x9D,
};

// defineFunction2 flags (the u16 as stored, little-endian).
enum FunctionFlags : uint16_t {
  kPreloadThis = 0x0001,
  kSuppressThis = 0x0002,
  kPreloadArguments = 0x0004,
  kSuppressArguments = 0x0008,
  kPreloadSuper = 0x0010,
  kSuppressSuper = 0x0020,
  kPreloadRoot = 0x0040,
  kPreloadParent = 0x0080,
  kPreloadGlobal = 0x0100,
};

// A value for Push.
struct Value {
  enum Kind { kString, kDouble, kNull, kUndefined, kRegister, kBool, kInt } kind = kUndefined;
  std::string s;
  double d = 0;
  int32_t i = 0;
  static Value Str(std::string v) { Value x; x.kind = kString; x.s = std::move(v); return x; }
  static Value Num(double v) { Value x; x.kind = kDouble; x.d = v; return x; }
  static Value Int(int32_t v) { Value x; x.kind = kInt; x.i = v; return x; }
  static Value Reg(int r) { Value x; x.kind = kRegister; x.i = r; return x; }
  static Value Bool(bool v) { Value x; x.kind = kBool; x.i = v ? 1 : 0; return x; }
  static Value Null() { Value x; x.kind = kNull; return x; }
  static Value Undefined() { Value x; x.kind = kUndefined; return x; }
};

class As2Writer {
 public:
  using Label = int;

  void Op(uint8_t op) { code_.push_back(op); }

  void Push(std::initializer_list<Value> values) {
    std::vector<uint8_t> b;
    for (const Value& v : values) {
      switch (v.kind) {
        case Value::kString:
          b.push_back(0);
          b.insert(b.end(), v.s.begin(), v.s.end());
          b.push_back(0);
          break;
        case Value::kDouble: {  // SWF stores the high word first
          b.push_back(6);
          uint64_t bits;
          std::memcpy(&bits, &v.d, 8);
          const uint32_t hi = static_cast<uint32_t>(bits >> 32), lo = static_cast<uint32_t>(bits);
          for (int k = 0; k < 4; ++k) b.push_back(static_cast<uint8_t>((hi >> (8 * k)) & 0xFF));
          for (int k = 0; k < 4; ++k) b.push_back(static_cast<uint8_t>((lo >> (8 * k)) & 0xFF));
          break;
        }
        case Value::kInt:
          b.push_back(7);
          for (int k = 0; k < 4; ++k) b.push_back(static_cast<uint8_t>((uint32_t(v.i) >> (8 * k)) & 0xFF));
          break;
        case Value::kNull: b.push_back(2); break;
        case Value::kUndefined: b.push_back(3); break;
        case Value::kRegister:
          b.push_back(4);
          b.push_back(static_cast<uint8_t>(v.i));
          break;
        case Value::kBool:
          b.push_back(5);
          b.push_back(static_cast<uint8_t>(v.i));
          break;
      }
    }
    Long(kActPush, b);
  }

  void StoreRegister(int r) { Long(kActStoreRegister, {static_cast<uint8_t>(r)}); }

  Label NewLabel() {
    labels_.push_back(-1);
    return static_cast<Label>(labels_.size() - 1);
  }
  void Bind(Label l) { labels_[static_cast<size_t>(l)] = static_cast<int>(code_.size()); }
  void Jump(Label l) { Branch(kActJump, l); }
  void If(Label l) { Branch(kActIf, l); }  // pops a value; jumps when true

  // defineFunction2. `params` are (register, name) pairs; register 0 means "not in
  // a register". `body` must be a finished writer (its labels resolved).
  void DefineFunction2(const std::string& name, uint8_t register_count, uint16_t flags,
                       const std::vector<std::pair<uint8_t, std::string>>& params, As2Writer& body) {
    const std::vector<uint8_t> code = body.Finish();
    std::vector<uint8_t> b(name.begin(), name.end());
    b.push_back(0);
    b.push_back(static_cast<uint8_t>(params.size() & 0xFF));
    b.push_back(static_cast<uint8_t>(params.size() >> 8));
    b.push_back(register_count);
    b.push_back(static_cast<uint8_t>(flags & 0xFF));
    b.push_back(static_cast<uint8_t>(flags >> 8));
    for (const auto& [reg, pname] : params) {
      b.push_back(reg);
      b.insert(b.end(), pname.begin(), pname.end());
      b.push_back(0);
    }
    b.push_back(static_cast<uint8_t>(code.size() & 0xFF));
    b.push_back(static_cast<uint8_t>(code.size() >> 8));
    Long(kActDefineFunction2, b);
    code_.insert(code_.end(), code.begin(), code.end());  // the body follows inline
  }

  // Resolves the branches and returns the bytecode (without the trailing
  // ActionEnd, which DoAction adds).
  std::vector<uint8_t> Finish() {
    for (const Fixup& f : fixups_) {
      const int target = labels_[static_cast<size_t>(f.label)];
      const int offset = target - static_cast<int>(f.after);
      code_[f.at] = static_cast<uint8_t>(offset & 0xFF);
      code_[f.at + 1] = static_cast<uint8_t>((offset >> 8) & 0xFF);
    }
    fixups_.clear();
    return code_;
  }

  bool AllLabelsBound() const {
    for (int l : labels_) if (l < 0) return false;
    return true;
  }

 private:
  struct Fixup {
    size_t at;     // where the 16-bit offset goes
    size_t after;  // offset is relative to the end of the branch action
    Label label;
  };

  void Long(uint8_t op, const std::vector<uint8_t>& body) {
    code_.push_back(op);
    code_.push_back(static_cast<uint8_t>(body.size() & 0xFF));
    code_.push_back(static_cast<uint8_t>(body.size() >> 8));
    code_.insert(code_.end(), body.begin(), body.end());
  }
  void Branch(uint8_t op, Label l) {
    code_.push_back(op);
    code_.push_back(2);
    code_.push_back(0);
    const size_t at = code_.size();
    code_.push_back(0);
    code_.push_back(0);
    fixups_.push_back({at, code_.size(), l});
  }

  std::vector<uint8_t> code_;
  std::vector<int> labels_;
  std::vector<Fixup> fixups_;
};

inline Tag DoActionTag(std::vector<uint8_t> code) {
  code.push_back(0);  // ActionEnd
  Tag t;
  t.code = kDoAction;
  t.body = std::move(code);
  return t;
}

}  // namespace fable2::swf
