#pragma once
#include <memory>
#include <string_view>
#include <utility>
namespace gushchizm {
enum Key : int { None=0, Enter=13, Backspace=8, Escape=27, Tab=9, Up=256, Down, Left, Right, PgUp, PgDn, Home, End, F1, Quit };
class Terminal {
    struct Impl;
    std::unique_ptr<Impl> p;
public:
    Terminal(); // enable input, alternate screen, hide cursor
    ~Terminal();
    std::pair<int,int> size() const; // columns, rows
    int key(); // next nonblocking key: ASCII, Key enum, None if empty, Quit on Ctrl+C/termination
    void write(std::string_view ansi); // UTF-8
};
}
