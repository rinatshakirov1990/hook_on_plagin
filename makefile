MAKEFILENAME = makefile

PRO_MACHINE_TYPE = x86e_win64
PROTOOL_SRC = C:\Program Files\PTC\Creo 8.0.12.0\Common Files\protoolkit
PROTOOL_SYS = $(PROTOOL_SRC)\$(PRO_MACHINE_TYPE)
OUT_DIR = x64\Release
TARGET = $(OUT_DIR)\panel_drawings.dll

CC = cl
LINK = link

INCS = /I"$(PROTOOL_SRC)\includes"
DEFS = /DPRO_MACHINE=36 /DPRO_OS=4 /DPRO_USE_VAR_ARGS /D_USRDLL /D_WINDLL
CFLAGS = /nologo /EHsc /W3 /MD /O2 /std:c++17 $(DEFS) $(INCS)

PTCLIBS = "$(PROTOOL_SYS)\obj\protk_dllmd_NU.lib" \
          "$(PROTOOL_SYS)\obj\ucore.lib" \
          "$(PROTOOL_SYS)\obj\udata.lib"
SYSLIBS = kernel32.lib user32.lib wsock32.lib advapi32.lib mpr.lib winspool.lib netapi32.lib psapi.lib gdi32.lib shell32.lib comdlg32.lib ole32.lib ws2_32.lib

OBJS = $(OUT_DIR)\panel_drawings.obj

all: $(TARGET)

$(OUT_DIR):
	if not exist "$(OUT_DIR)" mkdir "$(OUT_DIR)"

$(OUT_DIR)\panel_drawings.obj: src\panel_drawings.cpp $(OUT_DIR)
	$(CC) $(CFLAGS) /Fo"$(OUT_DIR)\\" /c src\panel_drawings.cpp

$(TARGET): $(OBJS)
	$(LINK) /nologo /dll /machine:amd64 /out:"$(TARGET)" $(OBJS) $(PTCLIBS) $(SYSLIBS)

clean:
	if exist "$(OUT_DIR)\panel_drawings.obj" del "$(OUT_DIR)\panel_drawings.obj"
	if exist "$(TARGET)" del "$(TARGET)"
