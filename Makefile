# MinGW-w64 i686, Windows XP SP3 (PE subsystem 5.00)
CXX = i686-w64-mingw32-g++
CXXFLAGS = -std=c++98 -O2 -Wall -Wextra -DWINVER=0x0501 -D_WIN32_WINNT=0x0501 -D_WIN32_IE=0x0600
# -O2 в main.cpp/service.cpp ломает разбор аргументов CLI и выбрасывает
# строковые сообщения службы, поэтому эти единицы — с -O1; остальной код -O2.
CRITICAL_CXXFLAGS = -std=c++98 -O1 -Wall -Wextra -DWINVER=0x0501 -D_WIN32_WINNT=0x0501 -D_WIN32_IE=0x0600
LDFLAGS = -mwindows -static
LIBS = -lole32 -loleaut32 -luuid -lcomctl32 -lcomdlg32

SRCS = $(wildcard src/*.cpp)
OBJS = $(SRCS:.cpp=.o)
TARGET = opcda_modbus.exe

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $(TARGET) $(LDFLAGS) $(LIBS)

src/service.o: src/service.cpp include/service.h
	$(CXX) $(CRITICAL_CXXFLAGS) -Iinclude -c $< -o $@

src/main.o: src/main.cpp include/config.h include/service.h include/gui.h
	$(CXX) $(CRITICAL_CXXFLAGS) -Iinclude -c $< -o $@

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -Iinclude -c $< -o $@

clean:
	-del $(OBJS) $(TARGET) 2>nul