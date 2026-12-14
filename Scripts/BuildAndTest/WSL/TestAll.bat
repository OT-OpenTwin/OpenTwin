@ECHO OFF
IF "%~1"=="" (
	CALL "%~dp0..\TestAll.bat" WSL
) ELSE (
	CALL "%~dp0..\TestAll.bat" %1 WSL
)
