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
            "  pt-br = Alfa (credit: Dio Carvalho, human)\n\n" +
            "[Launcher_Beta]\n" +
            "  en = Beta\n\n" +
            "[Game_Gamma]\n" +
            "  en = Gamma Value\n" +
            "  pt-br = Valor Gama (credit: Whoever, human)\n\n" +
            "[Launcher_Greeting]\n" +
            "  en = Hello {0}\n" +
            "  pt-br = Olá {0} (credit: Jane, machine)\n\n" +
            "[game-locales]\n" +
            "  en-uk\n" +
            "  pt-br\n");

        Localization.UseLocaleFileForTest(file);
        try
        {
            // Locales discovered: en always first, then the rest sorted.
            Check(Localization.AvailableLocales.Count >= 2, "not enough locales discovered");
            Check(Localization.AvailableLocales[0] == "en", "en is not first");
            Check(Localization.AvailableLocales.Contains("pt-br"), "pt-br not discovered");
            Check(Localization.GetDisplayName("en") == "English", "English display name missing");
            Check(Localization.GetDisplayName("pt-br") == "Português (Brasil)", "pt-br display name missing");

            // Per-string credit and human flags come from the suffix.
            Check(Localization.GetTranslation("Launcher_Alpha", "pt-br", null).Credit == "Dio Carvalho", "credit missing");
            Check(Localization.GetTranslation("Launcher_Alpha", "pt-br", null).Human == true, "human flag missing");
            Check(Localization.GetTranslation("Launcher_Greeting", "pt-br", null).Credit == "Jane", "machine credit missing");
            Check(Localization.GetTranslation("Launcher_Greeting", "pt-br", null).Human == false, "machine flag missing");
            // English lines default to the project's credit.
            Check(Localization.GetTranslation("Launcher_Alpha", "en", null).Credit == "Fable 2 Recompiled", "en default credit missing");
            // The game-locales list is reported.
            Check(Localization.KnownGameLocales.SequenceEqual(new[] { "en-uk", "pt-br" }), "game-locales wrong");

            // SetLocale applies only valid locales.
            Check(!Localization.SetLocale(null), "null locale accepted");
            Check(!Localization.SetLocale("xx"), "unknown locale accepted");
            Check(Localization.SetLocale("pt-br"), "pt-br refused");
            Check(Localization.CurrentLocale == "pt-br", "current locale not set");

            // A key in the active locale wins over English.
            Check(Localization.GetText("Launcher_Alpha") == "Alfa", "active locale text not used");
            Check(Localization.GetText("Launcher_Alpha", "en") == "Alpha", "en explicitly refused");

            // A key missing from the locale falls back to English, then to the raw id.
            Check(Localization.GetText("Launcher_Beta", "pt-br") == "Beta", "English fallback failed");
            Check(Localization.GetText("Game_Gamma", "pt-br") == "Valor Gama", "pt-br missing text");
            Check(Localization.GetText("Game_Gamma", "en") == "Gamma Value", "en rejected");
            Check(Localization.GetText("Game_Gamma", "xx") == "Gamma Value", "unknown locale should fall back to en");
            Check(Localization.GetText("Launcher_Delta", "en") == "Launcher_Delta", "missing key did not fall back to id");

            // Placeholders are formatted with args.
            Check(Localization.GetText("Launcher_Greeting", "en", "World") == "Hello World", "placeholder formatting failed");
            Check(Localization.GetText("Launcher_Greeting", "pt-br", "World") == "Olá World", "placeholder formatting pt-br failed");

            // GetTranslation reports the text actually used plus its credit and fallback.
            var alpha = Localization.GetTranslation("Launcher_Alpha", "pt-br", null);
            Check(alpha.Text == "Alfa" && alpha.FromEnglish == false, "translated text wrong");
            var beta = Localization.GetTranslation("Launcher_Beta", "pt-br", null);
            Check(beta.Text == "Beta" && beta.FromEnglish == true, "fallback not reported");

            // Missing-ness is visible per locale.
            Check(Localization.GetMissing("pt-br").Contains("Launcher_Beta"), "Launcher_Beta not reported missing");
            Check(!Localization.GetMissing("pt-br").Contains("Launcher_Greeting"), "Launcher_Greeting wrongly reported missing");
            Check(Localization.GetMissing("en").Count == 0, "en missing keys");

            // Parentheses in text are not treated as suffixes; unknown suffix keys fall back to plain text.
            File.WriteAllText(file,
                "# comment\n" +
                "no-colon line\n" +
                "[Launcher_Format]\n" +
                "  en = Formatted {0}\n\n" +
                "[Launcher_TextWithParens]\n" +
                "  en = Mesclar Português (Brasil)\n\n" +
                "[Launcher_Empty]\n" +
                "  en =\n");
            Localization.ResetCacheForTest();
            Check(Localization.GetText("Launcher_Format", "en", "World") == "Formatted World", "parsed key wrong");
            Check(Localization.GetText("Launcher_TextWithParens", "en") == "Mesclar Português (Brasil)", "paren text wrongly split");
            Check(Localization.GetText("Launcher_Empty", "en") == "Launcher_Empty", "empty text was not skipped");
        }
        finally
        {
            Localization.UseLocaleFileForTest(null);
            Localization.ResetCacheForTest();
        }

        // The shipped file loads, every key has English, and the keys the launcher wires up are present.
        Check(Localization.GetMissing("en").Count == 0, "shipped file: keys missing English");
        Check(Localization.GetText("Launcher_Graphics", "en") == "Graphics", "shipped en missing Launcher_Graphics");
        Check(Localization.GetText("Launcher_Graphics", "pt-br") == "Gráficos", "shipped pt-br missing Launcher_Graphics");
        Check(Localization.GetText("Launcher_MergePortuguesePack", "pt-br") == "Mesclar Português (Brasil)", "paren text wrongly split (pt-br)");
        Check(Localization.GetText("Launcher_RemovePortuguesePack", "pt-br") == "Remover Português (Brasil)", "paren text wrongly split (pt-br remove)");
        Check(Localization.GetText("Game_QuitMenuItem", "en") == "Quit", "shipped en missing Game_QuitMenuItem");
        Check(Localization.GetText("Game_QuitMenuItem", "pt-br") == "Sair", "shipped pt-br missing Game_QuitMenuItem");
        Check(Localization.GetTranslation("Launcher_Graphics", "pt-br", null).Credit == "Dio Carvalho", "shipped file: pt-br credit missing");
        Check(Localization.GetTranslation("Launcher_Graphics", "pt-br", null).Human == true, "shipped file: pt-br human flag missing");

        // The game's known locales are listed.
        var known = Localization.KnownGameLocales;
        Check(known.Count == 14, "shipped file: wrong [game-locales] count");
        foreach (string code in new[] { "cs-cz", "de-de", "en-uk", "es-es", "fr-fr", "hu-hu", "it-it", "ja-jp", "ko-kr", "pl-pl", "ru-ru", "sk-sk", "zh-cht", "es-la" })
            Check(known.Contains(code), "shipped file: missing game locale " + code);
        Console.WriteLine("Localization tests passed.");
    }
}
