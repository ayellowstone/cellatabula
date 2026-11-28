@echo off
rem Visual Studio ile derleme: "x64 Native Tools Command Prompt for VS" icinden calistirin.
rc /nologo app.rc || exit /b 1
cl /nologo /O2 /EHsc /std:c++17 /utf-8 /W3 /DUNICODE /D_UNICODE main.cpp app.res ^
   /Fe:CellaTabula.exe ^
   /link /SUBSYSTEM:WINDOWS /MANIFEST:NO ^
   comctl32.lib comdlg32.lib shell32.lib ole32.lib uxtheme.lib uuid.lib bcrypt.lib crypt32.lib dwmapi.lib advapi32.lib gdi32.lib user32.lib
