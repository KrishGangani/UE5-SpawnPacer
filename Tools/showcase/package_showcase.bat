@echo off
rem P02 SpawnPacer - package the Showcase (media only) as its own standalone Win64 Development build.
rem It never touches the benchmark package (..\..\Build): staging and archive go to ..\..\Build_Showcase (git-ignored).
rem The cook uses the project's usual Saved\Cooked folder, which every cook-by-the-book rewrites.
rem Only the live map is cooked (-MapsToCook, ProjectParams.cs:1193; -map, :968). The cooker gets mesh distance fields for
rem this cook only (-AdditionalCookerOptions, ProjectParams.cs:26,758; -stagingdirectory :922), because Lumen's software
rem tracing needs them and the project config keeps the engine default (off).
rem Output: ..\..\Build_Showcase\Windows\SpawnPacer.exe
rem Run it through the machine-wide queue (tools\ue_queue.py), never directly.
setlocal
set "UE_ROOT=C:\Program Files\Epic Games\UE_5.8"
set "PROJECT=%~dp0..\..\SpawnPacer\SpawnPacer.uproject"
set "OUT=%~dp0..\..\Build_Showcase"
set "MAP=/Game/Showcase/Maps/Showcase_Live"

call "%UE_ROOT%\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun -project="%PROJECT%" -noP4 -utf8output -unattended -platform=Win64 -clientconfig=Development -build -cook -stage -pak -archive -map=%MAP% -MapsToCook=%MAP% -stagingdirectory="%OUT%\Staged" -archivedirectory="%OUT%" -AdditionalCookerOptions="-ini:Engine:[/Script/Engine.RendererSettings]:r.GenerateMeshDistanceFields=True"
exit /b %ERRORLEVEL%
