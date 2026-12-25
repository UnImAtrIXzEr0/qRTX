# Translations

qRTX is written in English. German is the only complete translation and the only one built into
the program (Preferences > Language). The default is English.

| File | What |
|---|---|
| `de.ts` | German texts of qRTX |
| `qtbase_de.ts` | German texts of Qt itself (standard buttons, file dialog), from the Qt translations 6.4 (GPL-3.0 / LGPL-3.0). Not edited here. |
| other `*.ts` | Come from qdmr, do not cover the texts of qRTX and are not built in. |

## New or changed texts

The test `GermanTranslation` (part of the unit tests, also in CI) fails if a text has no German
translation or if a placeholder such as `%1` got lost. To fix it:

1. `i18n/translations.py update` takes the new texts over into `de.ts` (needs `lupdate`, package
   `qt6-l10n-tools`).
2. Translate the entries marked `type="unfinished"` in `de.ts`, by hand or with Qt Linguist, and
   remove that mark.
3. Run `i18n/translations.py check`.

## Rules for the German texts

- Polite form ("Sie"), or no address at all where possible.
- Names of menu entries on the radio stay English, because the radio shows them in English: all
  row names on the page Device Settings, "Memory Banks", "Destinations", "Save Channel".
- The test report is always written in English, whatever the language of qRTX is.
- Details of errors that come from the library (`errMsg()` without `tr()`) and the log stay
  English.
- Keyboard shortcuts in `de.ts` are written with `Ctrl`, not `Strg`: Qt parses them.
