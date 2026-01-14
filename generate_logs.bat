@echo off
setlocal enabledelayedexpansion
echo on

cd /d "%~dp0"

set messages[0]=Application started
set messages[1]=Low memory detected
set messages[2]=Failed to connect to database
set messages[3]=System shutdown initiated
set messages[4]=Backup completed successfully
set messages[5]=High CPU usage detected
set messages[6]=File not found: config.json
set messages[7]=User logged in
set messages[8]=Security breach detected
set messages[9]=System update available
set messages[10]=Database connection timeout
set messages[11]=Memory allocation failed
set messages[12]=High network latency detected
set messages[13]=System crash imminent
set messages[14]=Network connection lost

set levels[0]=INFO
set levels[1]=WARNING
set levels[2]=ERROR
set levels[3]=CRITICAL

echo Log Generator is running
echo Current working directory: %CD%
echo Logs will be saved to: %CD%\example.log
echo.

echo [%date% %time%] INFO: Log file initialized > example.log

echo Starting to generate logs continuously...
echo Press Ctrl+C anytime if you want to stop.
echo.

:main
    for /f "tokens=2 delims==" %%I in ('wmic os get localdatetime /value') do set datetime=%%I
    set timestamp=!datetime:~0,4!-!datetime:~4,2!-!datetime:~6,2! !datetime:~8,2!:!datetime:~10,2!:!datetime:~12,2!
    
    set /a msgIndex=%random% %% 15
    set /a levelIndex=%random% %% 4
    
    set logEntry=[!timestamp!] !levels[%levelIndex%]!: !messages[%msgIndex%]!
    echo Writing log: !logEntry!
    echo !logEntry!>> example.log
    
    timeout /t 1 /nobreak >nul
    
    goto main
