# Перенос на рабочий компьютер

В репозитории сохранены исходники, готовая DLL с выбором исполнений, тесты,
настройки шаблона, модель-пример, пять чертежей для сравнения и HANDOFF.md
с точкой продолжения разработки. Текущая DLL рассчитана на Creo 8.0.12.0 x64.

1. Клонируйте репозиторий, например в короткую папку с латинским именем:

   ```text
   git clone https://github.com/rinatshakirov1990/hook_on_plagin.git
   ```

2. В папке `hook_on_plagin` запустите `setup.bat`. Он создаёт локальные
   `protk.dat`, `config.pro` и `start_creo_local.bat` с путями этого компьютера.
   Установки других основных версий Creo автоматически не выбираются.

   Из PowerShell настройку также можно выполнить так:

   ```powershell
   .\tools\setup_local.ps1
   ```

   Если Creo установлен в нестандартной папке:

   ```powershell
   .\tools\setup_local.ps1 -CreoRoot 'D:\PTC\Creo 8.0.12.0'
   ```

3. Запустите `start_creo_with_plugin.bat`. Если Creo уже открыт, можно
   зарегистрировать созданный `protk.dat` через Tools → Auxiliary Applications
   и запустить `panel_drawings`.

4. Для проверки скопируйте файлы из `examples/hook_on/input` в отдельную папку
   и назначьте её рабочим каталогом Creo. Откройте `HOOK_ON_1200_600` как Generic,
   нажмите «Создать чертежи панелей», отметьте нужные исполнения и нажмите
   «Создать чертежи, PDF и DXF» в окне выбора, затем выбрать общую папку для
   PDF и DXF. В `config/panel_drawings.cfg` уже указаны
   `TEMPLATE HOOK_ON_1200_600` и `DXF_TEMPLATE flat_to_dxf`.

5. `examples/hook_on/expected` содержит готовые чертежи предыдущей проверенной
   компоновки. Используйте их для сравнения; если положить их в рабочую папку
   заранее, плагин пропустит существующие чертежи.

При ручной настройке скопируйте `protk.dat.sample` и укажите `EXEC_FILE` на
`bin\creo8\panel_drawings.dll`, а `TEXT_DIR` — на корень клонированного репозитория.
Образец строки регистрации находится в `config.pro.sample`.

Для компиляции нужны Visual Studio 2019/v142 и SDK Creo 8. Команда сборки и
автотестов: `tools/build_and_test.ps1`. Затем используйте
`tools/setup_local.ps1 -UseLocalBuild`, чтобы регистрация указывала на собранную DLL
в `x64/Release`, а не на сохранённую копию в `bin/creo8`.

PDF-документация PTC и установленный SDK не включены в Git. На рабочем компьютере
их можно взять из установленного Creo Toolkit (`Common Files/protoolkit/tkuse.pdf`
и `includes`). Руководство по использованию плагина — [USAGE_RU.md](USAGE_RU.md).
