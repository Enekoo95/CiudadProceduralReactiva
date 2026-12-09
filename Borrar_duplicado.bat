@echo off
cd /d "%~dp0"
if exist "Source\CiudadReactiva\CityPerson.h" (
  del /f /q "Source\CiudadReactiva\CityPerson.h"
  echo Borrado Source\CiudadReactiva\CityPerson.h
) else (
  echo No hay duplicado que borrar.
)
if exist "Source\CiudadReactiva\CityPerson.cpp" del /f /q "Source\CiudadReactiva\CityPerson.cpp"
timeout /t 3 >nul
