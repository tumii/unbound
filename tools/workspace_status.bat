REM Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

@echo off
rem Bazel workspace status: the commit the build is made from.
for /f "delims=" %%c in ('git rev-parse HEAD 2^>nul') do (
  echo STABLE_GIT_COMMIT %%c
  exit /b 0
)
echo STABLE_GIT_COMMIT unknown
exit /b 0
