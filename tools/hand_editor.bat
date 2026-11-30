@echo off
rem The hand editor: hand_editor.bat [ITEM] (knife by default; pm, k98k).
rem Drag the hands and their numbers, press Export, then run
rem   python tools\apply_hand_pose.py
rem to put what it wrote (hand_pose_export.json) into data\weapons.json.
cd /d "%~dp0.."
set ITEM=%1
if "%ITEM%"=="" set ITEM=knife
build\src\Release\game.exe --hand-editor --hold %ITEM%
