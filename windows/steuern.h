// Was das Display am PC auslösen darf: Finger, Lautstärke, Tasten. Alles läuft in einem eigenen Thread.
#pragma once
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <windows.h>

class Steuerung {
public:
    explicit Steuerung(std::function<void(const std::string &)> ton); // ton: Lautstärke und Stummschaltung haben sich geändert
    ~Steuerung(); // lässt einen noch liegenden Finger los
    enum { HOCH, RUNTER, BEWEGT };
    void finger(int was, bool maus, POINT p); // Punkt in Bildschirmkoordinaten
    void befehl(const std::string &name, const std::string &wert);
    void ton_melden(); // beim nächsten Mal auch ohne Änderung
    static bool selbsttest(std::string &bericht);
private:
    struct Auftrag { int was = -1; bool maus = false; POINT p = {}; std::string name, wert; };
    std::function<void(const std::string &)> ton;
    std::mutex m;
    std::condition_variable da;
    std::deque<Auftrag> liste; // unter m
    bool ende = false, melden = true;
    std::thread t;
    void laufen();
};
