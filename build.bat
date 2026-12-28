@echo off
setlocal
set "TYCAPTURE_BUILD_VERSION="
rem Derive the executable name from the same version used by the UI.
for /f "tokens=3" %%V in ('findstr /b /c:"#define TYCAPTURE_VERSION " "%~dp0src\version.h"') do set "TYCAPTURE_BUILD_VERSION=%%~V"
if not defined TYCAPTURE_BUILD_VERSION (
  echo Software version not found in src/version.h.
  exit /b 1
)
rem Require the matching Word manual in the release package.
set "TYCAPTURE_MANUAL_VERSION="
if exist "%~dp0assets\help\manual-version.txt" set /p "TYCAPTURE_MANUAL_VERSION="<"%~dp0assets\help\manual-version.txt"
if not "%TYCAPTURE_MANUAL_VERSION%"=="%TYCAPTURE_BUILD_VERSION%" (
  echo Update and render the user manual for version %TYCAPTURE_BUILD_VERSION% before building.
  exit /b 1
)
if not exist "%~dp0assets\help\TYcapture-AI-manual.docx" (
  echo Word manual not found.
  exit /b 1
)
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
  echo Visual Studio Build Tools not found.
  exit /b 1
)
for /f "usebackq tokens=*" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%I"
if not defined VSROOT (
  echo C++ build tools not found.
  exit /b 1
)
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist "%~dp0build" mkdir "%~dp0build"
pushd "%~dp0build"
rc /nologo /c65001 /fo tycapture.res ..\src\tycapture.rc || (popd & exit /b 1)
 cl /nologo /O2 /std:c++17 /EHsc /W4 /utf-8 /MT /DUNICODE /D_UNICODE /I ..\src /Fe:"TYcapture-AI-%TYCAPTURE_BUILD_VERSION%.exe" ..\src\main.cpp ..\src\online_update.cpp ..\src\embedded_help.cpp ..\src\capture_folder.cpp ..\src\display_catalog.cpp ..\src\test_card.cpp ..\src\test_card_window.cpp ..\src\view_settings.cpp ..\src\device_catalog.cpp ..\src\device_settings.cpp ..\src\camera_control_settings.cpp ..\src\crosshair.cpp ..\src\windowless_renderer.cpp ..\src\preview.cpp ..\src\preview_hevc.cpp ..\src\preview_still.cpp ..\src\avi_master.cpp ..\src\audio_input.cpp ..\src\still_event_queue.cpp ..\src\still_settings.cpp ..\src\still_branch.cpp ..\src\still_trigger.cpp ..\src\video_flip.cpp ..\src\frame_buffer.cpp ..\src\frame_callback.cpp ..\src\image_encode.cpp ..\src\overlay_image.cpp ..\src\overlay_composition.cpp ..\src\clipboard_image.cpp ..\src\numbered_snapshot.cpp ..\src\snapshot_worker.cpp ..\src\snapshot_timestamp.cpp ..\src\snapshot_settings.cpp ..\src\paused_render.cpp ..\src\image_controls.cpp ..\src\auto_tune_metrics.cpp ..\src\auto_tune.cpp ..\src\auto_tune_session.cpp ..\src\recording_progress.cpp ..\src\recording_settings.cpp ..\src\recording_target.cpp ..\src\startup_options.cpp ..\src\recording_queue.cpp ..\src\recording_callback.cpp ..\src\audio_preroll.cpp ..\src\hevc_bitrate.cpp ..\src\hevc_video_format.cpp ..\src\hevc_audio_format.cpp ..\src\hevc_recorder.cpp ..\src\hevc_writer.cpp ..\src\wmv_profile.cpp ..\src\focus_target.cpp ..\src\frame_crop.cpp ..\src\focus_selection.cpp ..\src\focus_candidates.cpp ..\src\focus_candidate_worker.cpp ..\src\candidate_selection.cpp ..\src\candidate_cancel.cpp ..\src\ai_assets.cpp ..\src\ai_runtime.cpp ..\src\object_detection.cpp ..\src\multi_target_tracker.cpp ..\src\auto_tracking_worker.cpp ..\src\auto_tracking_controller.cpp ..\src\tracking_inference.cpp ..\src\tracking_worker.cpp ..\src\tracking_controller.cpp ..\src\subject_inference.cpp ..\src\subject_mask.cpp ..\src\agent_protocol.cpp ..\src\agent_dispatch.cpp ..\src\agent_frame_worker.cpp ..\src\pipe_server.cpp ..\src\identity_codec.cpp ..\src\graph_events.cpp ..\src\video_layout.cpp ..\src\split_compositor.cpp ..\src\split_frame_assembler.cpp ..\src\split_frame_hub.cpp ..\src\split_capture.cpp ..\src\split_hevc_recording.cpp ..\src\split_audio_capture.cpp tycapture.res /link /subsystem:windows strmiids.lib ole32.lib oleaut32.lib user32.lib gdi32.lib msimg32.lib comctl32.lib windowscodecs.lib shlwapi.lib shell32.lib pathcch.lib advapi32.lib crypt32.lib mfuuid.lib mfplat.lib mfreadwrite.lib d3d9.lib winhttp.lib bcrypt.lib
set "RESULT=%ERRORLEVEL%"
if "%RESULT%"=="0" copy /Y "..\TYcapture-AI-Help.html" "TYcapture-AI-Help.html" >nul || set "RESULT=1"
if "%RESULT%"=="0" copy /Y "..\CHANGELOG.md" "CHANGELOG.md" >nul || set "RESULT=1"
if "%RESULT%"=="0" if /i "%~1"=="test" (call :run_tests || set "RESULT=1")
popd
exit /b %RESULT%

:run_tests
cl /nologo /std:c++17 /EHsc /W4 /utf-8 /MT /I ..\src /Fe:test_card_test.exe ..\tests\test_card_test.cpp test_card.obj || exit /b 1
.\test_card_test.exe || exit /b 1
cl /nologo /std:c++17 /EHsc /W4 /utf-8 /MT /I ..\src /Fe:auto_tune_test.exe ..\tests\auto_tune_test.cpp auto_tune.obj auto_tune_metrics.obj || exit /b 1
.\auto_tune_test.exe || exit /b 1
cl /nologo /std:c++17 /EHsc /W4 /utf-8 /MT /DUNICODE /D_UNICODE /I ..\src /Fe:agent_protocol_test.exe ..\tests\agent_protocol_test.cpp agent_protocol.obj strmiids.lib || exit /b 1
.\agent_protocol_test.exe || exit /b 1
cl /nologo /std:c++17 /EHsc /W4 /utf-8 /MT /DUNICODE /D_UNICODE /I ..\src /Fe:camera_control_settings_test.exe ..\tests\camera_control_settings_test.cpp camera_control_settings.obj advapi32.lib || exit /b 1
.\camera_control_settings_test.exe || exit /b 1
exit /b 0
