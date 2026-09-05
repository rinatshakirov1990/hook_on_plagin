# Project Instructions

Проект: плагин Creo Toolkit на C++.

При продолжении работы сначала прочитай [HANDOFF.md](HANDOFF.md), если файл
существует: там текущее состояние, результаты проверок и следующий шаг.

Мои пути для Creo 8:
C:\Program Files\PTC\Creo 8.0.12.0\Common Files\protoolkit

После клонирования на другой компьютер: `setup.bat` или `tools/setup_local.ps1`
подготавливает местные пути. Готовая DLL хранится в Git в `bin/creo8`;
для работы над кодом после сборки используйте `tools/setup_local.ps1 -UseLocalBuild`.

Документация:
- Локальные PDF: C:\project_C++\plagin\dox (tkuse.pdf — руководство 8.0.12.0).
  Если этой папки на новом компьютере нет, используйте `tkuse.pdf` и `includes`
  из установленного Creo 8 (`Common Files\protoolkit`).
- Ссылка на API: C:\project_C++\plagin\dox\api.txt. Сейчас она ведёт на справку 11.0;
  для этого плагина проверяй доступность и контракты API по установленному SDK Creo 8.

- Онлайн документация Creo Toolkit:
  file:///C:/Program%20Files/PTC/Creo%208.0.12.0/Common%20Files/protoolkit/protkdoc/manual0/loadApiWizard.html
  file:///C:/Program%20Files/PTC/Creo%208.0.12.0/Common%20Files/protoolkit/protkdoc/manual0/tkusetoc.htm

Перед ответами по Creo Toolkit сначала проверяй документацию:
1. C:\project_C++\plagin\dox\tkuse.pdf
2. документацию и заголовки установленного SDK Creo 8 по путям выше
3. онлайн документацию PTC по ссылке из api.txt

Если нужно найти функцию, структуру или пример, ищи в документации PTC и объясняй по ней.

Постоянная пользовательская настройка:
- Если пользователь спрашивает про оставшиеся токены или лимиты, сообщай доступную информацию явно.
- Если системный нижний бар Codex нельзя изменить из текущего проекта, говори об этом прямо и не обещай изменение интерфейса.
