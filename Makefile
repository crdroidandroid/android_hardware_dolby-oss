# Host build of the model + oracle replay test (the Android build uses Android.bp).
CXXFLAGS ?= -std=c++17 -O1 -g -Wall -Wextra
oracle_replay: core/DaxModel.cpp core/DaxXml.cpp test/oracle_replay.cpp core/*.h
	$(CXX) $(CXXFLAGS) -o $@ core/DaxModel.cpp core/DaxXml.cpp test/oracle_replay.cpp -lexpat
clean:
	rm -f oracle_replay
