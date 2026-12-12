/**
 * @file lab.cpp
 * @ingroup lab
 * @brief Unidad de compilación del Laboratorio Interactivo de Estructuras de Datos (`AEDAv Lab`).
 */

#include "lab.h"
#include "tui.h"
#include <iostream>

void RunInteractiveLab() {
    aedav_lab::LabTUI tui(std::cout);
    tui.runInteractive();
}
