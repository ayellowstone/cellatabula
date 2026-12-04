# MinGW-w64 ile derleme (Linux'ta çapraz derleme veya Windows'ta MSYS2)
CXX      = x86_64-w64-mingw32-g++
WINDRES  = x86_64-w64-mingw32-windres

CXXFLAGS = -O2 -std=c++17 -municode -DUNICODE -D_UNICODE -finput-charset=UTF-8 -Wall -Wno-missing-field-initializers
LDFLAGS  = -mwindows -municode -static -s
LIBS     = -lcomctl32 -lcomdlg32 -lshell32 -lole32 -luxtheme -luuid -lbcrypt -lcrypt32 -ldwmapi -ladvapi32 -lwininet -lgdi32 -luser32

TARGET = CellaTabula.exe

all: $(TARGET)

app.res.o: app.rc app.ico moonbrass.ico app.manifest resource.h $(wildcard preview/*)
	$(WINDRES) -O coff app.rc -o $@

$(TARGET): main.cpp lang.inc formatters.h resource.h app.res.o
	$(CXX) $(CXXFLAGS) main.cpp app.res.o -o $@ $(LDFLAGS) $(LIBS)

clean:
	rm -f $(TARGET) app.res.o

.PHONY: all clean
