@echo off
rem Local build: run this from an "x86 Native Tools Command Prompt for VS".
setlocal
if not exist build mkdir build
if not exist dist\native mkdir dist\native
set COMMON=/nologo /W3 /O2 /MT /GS- /EHsc /std:c++17 /utf-8 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0601 /DWINVER=0x0601 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /wd4996 /Fobuild\
cl %COMMON% /TC /DSQLITE_THREADSAFE=0 /DSQLITE_OMIT_LOAD_EXTENSION /DSQLITE_DEFAULT_MEMSTATUS=0 /DSQLITE_OMIT_DEPRECATED /c sqlite\sqlite3.c
if errorlevel 1 goto :fail
rc /nologo /fo build\app.res app.rc
if errorlevel 1 goto :fail
cl %COMMON% /I. /Isqlite /Isrc /c src\app.cpp src\models.cpp src\db.cpp src\biz_rules.cpp src\biz_reports.cpp src\biz_backup.cpp src\ui.cpp src\screens.cpp src\dialogs.cpp src\commands.cpp src\pdfwrite.cpp src\xlsxwrite.cpp src\main.cpp
if errorlevel 1 goto :fail
cl /nologo /MT /EHsc build\*.obj build\app.res /link /SUBSYSTEM:WINDOWS,6.01 /MACHINE:X86 /MANIFEST:EMBED /MANIFESTINPUT:app.manifest /OUT:dist\native\WorkLog.exe user32.lib gdi32.lib gdiplus.lib shell32.lib comdlg32.lib ole32.lib advapi32.lib
if errorlevel 1 goto :fail
echo Built dist\native\WorkLog.exe
goto :eof
:fail
echo BUILD FAILED
exit /b 1
