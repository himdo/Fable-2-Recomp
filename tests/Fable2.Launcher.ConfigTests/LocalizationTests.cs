using Fable2Launcher;

internal static class LocalizationTests
{
    private static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }

    public static void Run(string root)
    {
        string file = Path.Combine(root, "locales.txt");
        Directory.CreateDirectory(Path.GetDirectoryName(file)!);
        File.WriteAllText(file,
            "# a comment line\n\n" +
            "[Launcher_Alpha]\n" +
            "  en = Alpha\n" +
            "  de-de = Alfa (credit: Test Translator, human)\n\n" +
            "[Launcher_Beta]\n" +
            "  en = Beta\n\n" +
            "[Game_Gamma]\n" +
            "  en = Gamma Value\n" +
            "  de-de = Wert Gama (credit: Whoever, human)\n\n" +
            "[Launcher_Greeting]\n" +
            "  en = Hello {0}\n" +
            "  de-de = Hallo {0} (credit: Jane, machine)\n\n" +
            "[Game_Delta]\n" +
            "  en = Delta Value\n" +
            "  es-es = Valor Delta (credit: Tester, human)\n\n" +
            "[game-locales]\n" +
            "  en-uk\n" +
            "  de-de\n" +
            "\n[display-names]\n" +
            "  en = English\n" +
            "  de-de = Deutsch (Deutschland)\n" +
            "  en-uk = English (UK)\n");

        Localization.UseLocaleFileForTest(file);
        try
        {
            // Locales discovered: en always first, then the rest sorted.
            Check(Localization.AvailableLocales.Count >= 2, "not enough locales discovered");
            Check(Localization.AvailableLocales[0] == "en", "en is not first");
            Check(Localization.AvailableLocales.Contains("de-de"), "de-de not discovered");
            // A locale with only Game_* translations is not offered in the selector.
            Check(!Localization.AvailableLocales.Contains("es-es"), "game-only locale wrongly offered");
            Check(!Localization.SetLocale("es-es"), "game-only locale accepted");
            Check(Localization.GetDisplayName("en") == "English", "English display name missing");
            Check(Localization.GetDisplayName("de-de") == "Deutsch (Deutschland)", "de-de display name missing");
            Check(Localization.GetDisplayName("en-uk") == "English (UK)", "game-locale display name missing");
            Check(Localization.GetDisplayName("xx-yy") == "xx-yy", "unknown display name did not fall back to raw code");

            // Per-string credit and human flags come from the suffix.
            Check(Localization.GetTranslation("Launcher_Alpha", "de-de", null).Credit == "Test Translator", "credit missing");
            Check(Localization.GetTranslation("Launcher_Alpha", "de-de", null).Human == true, "human flag missing");
            Check(Localization.GetTranslation("Launcher_Greeting", "de-de", null).Credit == "Jane", "machine credit missing");
            Check(Localization.GetTranslation("Launcher_Greeting", "de-de", null).Human == false, "machine flag missing");
            // English lines default to the project's credit.
            Check(Localization.GetTranslation("Launcher_Alpha", "en", null).Credit == "Fable 2 Recompiled", "en default credit missing");
            // The game-locales list is reported.
            Check(Localization.KnownGameLocales.SequenceEqual(new[] { "en-uk", "de-de" }), "game-locales wrong");

            // SetLocale applies only valid locales.
            Check(!Localization.SetLocale(null), "null locale accepted");
            Check(!Localization.SetLocale("xx"), "unknown locale accepted");
            Check(Localization.SetLocale("de-de"), "de-de refused");
            Check(Localization.CurrentLocale == "de-de", "current locale not set");

            // A key in the active locale wins over English.
            Check(Localization.GetText("Launcher_Alpha") == "Alfa", "active locale text not used");
            Check(Localization.GetText("Launcher_Alpha", "en") == "Alpha", "en explicitly refused");

            // A key missing from the locale falls back to English, then to the raw id.
            Check(Localization.GetText("Launcher_Beta", "de-de") == "Beta", "English fallback failed");
            Check(Localization.GetText("Game_Gamma", "de-de") == "Wert Gama", "de-de missing text");
            Check(Localization.GetText("Game_Gamma", "en") == "Gamma Value", "en rejected");
            Check(Localization.GetText("Game_Gamma", "xx") == "Gamma Value", "unknown locale should fall back to en");
            Check(Localization.GetText("Launcher_Delta", "en") == "Launcher_Delta", "missing key did not fall back to id");

            // Placeholders are formatted with args.
            Check(Localization.GetText("Launcher_Greeting", "en", "World") == "Hello World", "placeholder formatting failed");
            Check(Localization.GetText("Launcher_Greeting", "de-de", "World") == "Hallo World", "placeholder formatting de-de failed");

            // GetTranslation reports the text actually used plus its credit and fallback.
            var alpha = Localization.GetTranslation("Launcher_Alpha", "de-de", null);
            Check(alpha.Text == "Alfa" && alpha.FromEnglish == false, "translated text wrong");
            var beta = Localization.GetTranslation("Launcher_Beta", "de-de", null);
            Check(beta.Text == "Beta" && beta.FromEnglish == true, "fallback not reported");

            // Missing-ness is visible per locale.
            Check(Localization.GetMissing("de-de").Contains("Launcher_Beta"), "Launcher_Beta not reported missing");
            Check(!Localization.GetMissing("de-de").Contains("Launcher_Greeting"), "Launcher_Greeting wrongly reported missing");
            Check(Localization.GetMissing("en").Count == 0, "en missing keys");

            // Parentheses in text are not treated as suffixes; unknown suffix keys fall back to plain text.
            File.WriteAllText(file,
                "# comment\n" +
                "no-colon line\n" +
                "[Launcher_Format]\n" +
                "  en = Formatted {0}\n\n" +
                "[Launcher_TextWithParens]\n" +
                "  en = Foo Bar (Baz)\n\n" +
                "[Launcher_Empty]\n" +
                "  en =\n");
            Localization.ResetCacheForTest();
            Check(Localization.GetText("Launcher_Format", "en", "World") == "Formatted World", "parsed key wrong");
            Check(Localization.GetText("Launcher_TextWithParens", "en") == "Foo Bar (Baz)", "paren text wrongly split");
            Check(Localization.GetText("Launcher_Empty", "en") == "Launcher_Empty", "empty text was not skipped");

            // Any Launcher_* translation makes a locale available.
            File.WriteAllText(file,
                "# comment line\n\n" +
                "[Launcher_Alpha]\n" +
                "  en = Alpha\n" +
                "  es-es = Alpha E (credit: Tester, human)\n\n" +
                "[Game_Gamma]\n" +
                "  en = Gamma Value\n" +
                "  en-uk = Wert Gamma (credit: Whoever, human)\n");
            Localization.ResetCacheForTest();
            Check(Localization.AvailableLocales.Contains("es-es"), "launcher locale missing");
            Check(!Localization.AvailableLocales.Contains("en-uk"), "game-only locale listed");
        }
        finally
        {
            Localization.UseLocaleFileForTest(null);
            Localization.ResetCacheForTest();
        }

        // The shipped file loads, every key has English, and the keys the launcher wires up are present.
        Check(Localization.GetMissing("en").Count == 0, "shipped file: keys missing English");
        Check(Localization.GetText("Launcher_Graphics", "en") == "Graphics", "shipped en missing Launcher_Graphics");
        Check(Localization.GetText("Game_QuitMenuItem", "en") == "Quit", "shipped en missing Game_QuitMenuItem");

        // The game's known locales are listed.
        var known = Localization.KnownGameLocales;
        Check(known.Count == 15, "shipped file: wrong [game-locales] count");
        foreach (string code in new[] { "cs-cz", "de-de", "en-uk", "es-es", "fr-fr", "hu-hu", "it-it", "ja-jp", "ko-kr", "pl-pl", "ru-ru", "sk-sk", "zh-cht", "es-la", "pt-br" })
            Check(known.Contains(code), "shipped file: missing game locale " + code);
        Console.WriteLine("Localization tests passed.");
    }
}
