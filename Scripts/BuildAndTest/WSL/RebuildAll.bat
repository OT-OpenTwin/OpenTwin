@ECHO OFF
IF "%~1"=="" (
	CALL "%~dp0..\RebuildAll.bat" WSL
) ELSE IF "%~2"=="" (
	CALL "%~dp0..\RebuildAll.bat" %1 WSL
) ELSE (
	CALL "%~dp0..\RebuildAll.bat" %1 %2 WSL
)
