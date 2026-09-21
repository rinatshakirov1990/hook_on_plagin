# Документация API

Целевая версия плагина: **Creo Parametric 8.0.12.0 / Pro/TOOLKIT**.

Основной источник контрактов функций — установленный SDK Creo 8:

- `Common Files/protoolkit/tkuse.pdf`
- `Common Files/protoolkit/includes`
- `Common Files/protoolkit/protkdoc/manual0/loadApiWizard.html`
- `Common Files/protoolkit/protkdoc/manual0/tkusetoc.htm`

На исходном компьютере пользователь также предоставил PDF в
`C:\project_C++\plagin\dox`. Его `api.txt` содержал ссылку на
[онлайн-справку PTC Pro/TOOLKIT 11.0](https://support.ptc.com/help/creo_toolkit/protoolkit_pma/r11.0/usascii/).
Эта онлайн-справка относится к другой версии: доступность и поведение функций
этого плагина следует проверять по установленным заголовкам и руководству Creo 8.

Проприетарные PDF и файлы SDK не включены в репозиторий. На другом компьютере
используйте документацию из своей установки PTC.

Для очистки временного DXF-чертежа проверены `tkuse.pdf` Creo 8, стр. 568,
1274–1275, и заголовки `ProDtlnote.h`, `ProDtlsyminst.h`, `ProAnnotation.h`,
`ProDrawing.h`, `ProSolid.h`. `ProDtlnoteRemove`/`ProDtlsyminstRemove` сохраняют
скрытое состояние после регенерации; `ProDrawingAnnotationErase` скрывает
аннотацию именно в указанном чертеже. Временные операции `Erase` для detail items
этой гарантии не дают. Размеры чертежа и модели обходятся разными функциями.
Дополнительный источник — [PTC: Access to Annotations (11.0)](https://support.ptc.com/help/creo_toolkit/protoolkit_pma/r11.0/usascii/creo_toolkit/user_guide/Access_to_Annotations.html);
наличие API и фактическое поведение проверены в установленном Creo 8.0.12.0.

Для диагностики запуска проверены `tkuse.pdf`, стр. 234–235 (семейные таблицы),
283–284 (подключение к сеансу) и заголовки `ProFamtable.h`, `ProFaminstance.h`,
`ProSheetmetal.h`, `ProCore.h`, `ProUIMessage.h`. `ProFamtableCheck` различает
отсутствующую и пустую таблицу; `ProFaminstanceIsFlatState` для обычной строки
может вернуть `PRO_TK_BAD_CONTEXT`. На пользовательском семействе 2827 также
нативно подтверждено `is_flat=1` у согнутых строк. Поэтому этот признак не
используется как фильтр геометрии: плагин связывает исполнения по `FLAT_SUFFIX`.
