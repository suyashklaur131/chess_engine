CXX      := g++
CXXFLAGS := -std=c++17 -O3 -march=native -Wall -Wextra -DNDEBUG
LDFLAGS  :=
SRCS     := src/main.cpp src/board.cpp
TARGET   := chess_engine

all: $(TARGET)

$(TARGET): $(SRCS) src/chess.h src/eval.h src/search.h src/opening_book.h
	$(CXX) $(CXXFLAGS) -o $@ $(SRCS) $(LDFLAGS)

debug:
	$(CXX) -std=c++17 -O0 -g -fsanitize=address,undefined -Wall -Wextra \
	        -o $(TARGET)_debug $(SRCS)

clean:
	rm -f $(TARGET) $(TARGET)_debug *.o

.PHONY: all debug clean
