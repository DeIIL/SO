CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -O2

all: raid_manager.exe

raid_manager.exe: main.cpp raid1.cpp raid1.hpp
	$(CXX) $(CXXFLAGS) main.cpp raid1.cpp -o raid_manager.exe

clean:
	del /f /q raid_manager.exe disk0.bin disk1.bin raid1_log.bin 2>nul || rm -f raid_manager.exe disk0.bin disk1.bin raid1_log.bin
