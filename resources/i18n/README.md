# UI localization

`en-ru.tsv` is the embedded UTF-8 catalog: English, a tab, Russian. Use literal `\n` for line breaks and matching `%1` placeholders for dynamic values.

The shared `UI::I18n::Controller` persists the selected language and refreshes open widgets. Standard captions, actions, tabs, placeholders and tooltips are translated automatically. Custom painters use `UI::I18n::text(...)`; node textures include the language revision.

Do not translate document contents, prompts, filenames, model identifiers or stored combo values. Set `i18nKeepText` on widgets containing user labels, `i18nDataView` on views of user documents, or `i18nSkip` on a subtree that owns its own localization. Combo translations are display-only.
