@REM v1.5.0: run from this project folder (Keil may start After Build commands in another folder)
@cd /d "%~dp0"
copy /b /y obj\W7500x_S2E_Boot.bin\ER_IROM1 + obj\W7500x_S2E_Boot.bin\ER_IROM2 obj\W7500x_S2E_Boot.bin\W7500x_S2E_Boot.bin
copy /b /y obj\W7500x_S2E_Boot.bin\W7500x_S2E_Boot.bin bin\W7500x_S2E_Boot.bin
copy /b /y obj\W7500x_S2E_Boot.hex bin\
REM v1.5.0: the production image is no longer made here by concatenating HEX files
REM (that left an EOF record in the middle and overwrote the committed W7500x_S2E_Production.hex on every build).

