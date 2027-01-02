// SatinOS.exe hält sich selbst aktuell, aus den Releases auf GitHub. Übernommen wird nur, was mit dem Schlüssel des Projekts
// unterschrieben ist.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct Update {
    enum Lage { NICHTS, SUCHT, NEU, LAEDT, FEHLER } lage = NICHTS;
    std::wstring version, fehler;
};
void update_start(void (*geaendert)()); // sucht gleich und danach einmal am Tag
Update update_stand();
void update_suchen();
void update_laden(void (*fertig)()); // fertig: die neue Datei liegt bereit, dieses Programm soll sich beenden
bool update_neustart();              // die neue Version starten, als Letztes vor dem Ende
void update_aufraeumen(unsigned long warten_auf); // alte Datei löschen, vorher auf das Ende des alten Programms warten

int versionen_vergleichen(const std::string &a, const std::string &b); // wie strcmp, 1.0.0 ist neuer als 1.0.0-beta.9
std::string neueste_version(const std::string &json, bool beta);       // aus der Liste der Releases, leer: keine
bool update_selbsttest(std::string &bericht);
