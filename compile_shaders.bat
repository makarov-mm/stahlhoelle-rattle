@echo off
setlocal
set "dest=%~1"
if not defined dest set "dest=%~dp0bin\Release\shaders"
if not exist "%dest%" mkdir "%dest%"
if not exist "%VULKAN_SDK%\Bin\glslangValidator.exe" (
  echo Install the Vulkan SDK and set VULKAN_SDK.
  exit /b 1
)
rem Hardware ray tracing needs SPIR-V 1.4 or newer (Vulkan 1.2).
for %%S in (raygen.rgen closesthit.rchit miss.rmiss shadow.rmiss) do (
  "%VULKAN_SDK%\Bin\glslangValidator.exe" --target-env vulkan1.2 -V "%~dp0shaders\%%S" -o "%dest%\%%S.spv"
  if errorlevel 1 exit /b 1
  "%VULKAN_SDK%\Bin\spirv-val.exe" --target-env vulkan1.2 "%dest%\%%S.spv"
  if errorlevel 1 exit /b 1
)
rem The compute tracer, water, light, glow and display run on any Vulkan 1.1 GPU (SPIR-V 1.3).
for %%S in (bvh.comp water.comp light.comp glow.comp display.comp) do (
  "%VULKAN_SDK%\Bin\glslangValidator.exe" --target-env vulkan1.1 -V "%~dp0shaders\%%S" -o "%dest%\%%S.spv"
  if errorlevel 1 exit /b 1
  "%VULKAN_SDK%\Bin\spirv-val.exe" --target-env vulkan1.1 "%dest%\%%S.spv"
  if errorlevel 1 exit /b 1
)
exit /b 0
