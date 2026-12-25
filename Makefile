# MinGW-w64 i686, Windows XP SP3 (PE subsystem 5.00)
CXX = i686-w64-mingw32-g++
CXXFLAGS = -std=c++98 -O2 -Wall -Wextra -DWINVER=0x0501 -D_WIN32_WINNT=0x0501 -D_WIN32_IE=0x0600
LDFLAGS = -mwindows -Wl,--subsystem,windows -Wl,--major-subsystem-version,5 -Wl,--minor-subsystem-version,0 -static-libgcc -static-libstdc++
LIBS = -lole32 -loleaut32 -luuid -lcomctl32 -lcomdlg32

SRCS = $(wildcard src/*.cpp)
OBJS = $(SRCS:.cpp=.o)
TARGET = opcda_modbus.exe

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $(TARGET) $(LDFLAGS) $(LIBS)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -Iinclude -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)