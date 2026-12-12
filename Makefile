# Host build of the model + oracle replay test (the Android build uses Android.bp).
CXXFLAGS ?= -std=c++17 -O1 -g -Wall -Wextra
all: oracle_replay engine_test
engine_test: core/DapEngine.cpp core/DaxModel.cpp core/DaxState.cpp core/DaxXml.cpp test/engine_test.cpp core/*.h
	$(CXX) $(CXXFLAGS) -o $@ core/DapEngine.cpp core/DaxModel.cpp core/DaxState.cpp core/DaxXml.cpp test/engine_test.cpp -lexpat -lpthread
oracle_replay: core/DaxModel.cpp core/DaxXml.cpp test/oracle_replay.cpp core/*.h
	$(CXX) $(CXXFLAGS) -o $@ core/DaxModel.cpp core/DaxXml.cpp test/oracle_replay.cpp -lexpat
clean:
	rm -f oracle_replay engine_test

# test/c2dec_test.cpp runs on the phone (arm64, platform libc++ ABI): see the build line in docs/c2-decoders.md.
