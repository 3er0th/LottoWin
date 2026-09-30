@ECHO OFF
SETLOCAL
SET IMPGEN=..\..\Bin\ImpGen.exe
SET ARCH=x64
SET SUBSYSTEM=WINDOWS
SET DIR=Build
SET NAME=WIN
SET DIR_NAME=%DIR%\%NAME%
SET BIN=%DIR_NAME%.exe
SET LIBS=KERNEL32.lib USER32.lib
SET ENV_MSG=This CMD file only executes in the %ARCH% Native Tools Command Prompt
SET OPT_CL=-c /nologo /permissive /W3 /GS- /Gy /D "_WIN32" /D "_WINDOWS" /D "UNICODE" /D "_UNICODE" /D "_CRT_SECURE_NO_WARNINGS" /D "_NO_CRT_STDIO_INLINE"
SET OPT_LINK=/OUT:%BIN% /ENTRY:WinMainCRTStartup /INCREMENTAL:NO /SUBSYSTEM:%SUBSYSTEM% /MACHINE:%ARCH% /NOCOFFGRPINFO /NOLOGO /NODEFAULTLIB

IF defined VSCMD_ARG_TGT_ARCH (
    IF %VSCMD_ARG_TGT_ARCH% NEQ %ARCH% (
        ECHO %ENV_MSG%
        PAUSE
        EXIT /b 1
    )
) else (
    ECHO %ENV_MSG%
    PAUSE
    EXIT /b 1
)

IF "%selfWrapped%"=="" (
  SET selfWrapped=true
  %ComSpec% /s /c ""%~0" %*"
  GOTO :EOF
)

ECHO:
ECHO *** %SUBSYSTEM% %ARCH% %BIN% ***
DEL /Q %DIR%\*.*
COPY %NAME%.* %DIR% > NUL

CL %DIR_NAME%.cpp /Fo:%DIR_NAME%.obj %OPT_CL% /Od
call :CHECK_ERROR

LINK %DIR_NAME%.obj %lIBS% %OPT_LINK%
call :CHECK_ERROR

%IMPGEN% %BIN% %DIR%
call :CHECK_ERROR

CL %DIR_NAME%.cpp /Fo:%DIR_NAME%.obj %OPT_CL% /O1 /Os /Oy /D "_IMPORT_H_"
call :CHECK_ERROR

ML64 /nologo /Fo %DIR%\Import.obj /c %DIR%\Import.asm
call :CHECK_ERROR

LINK %DIR_NAME%.obj %DIR%\Import.obj %OPT_LINK% /IGNORE:4108 /IGNORE:4254 /MERGE:.rdata=.data /ALIGN:16 /FIXED
call :CHECK_ERROR

ECHO:
ECHO %BIN%
DIR %BIN% | FIND "%NAME%.exe"
EXIT /b 0

:CHECK_ERROR
IF ERRORLEVEL == 1 (
    echo ERROR: %ERRORLEVEL%
    EXIT SUB
)
goto :EOF