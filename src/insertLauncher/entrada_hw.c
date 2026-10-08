// Codigos do kernel para teclas do SDL. Ver entrada_hw.h.
#include "entrada_hw.h"

#include "system/keymap_hw.h"
#include "system/keymap_sw.h"

hw_tipo_t entrada_hw(int codigo, SDLKey *tecla)
{
    static const struct {
        int hw;
        SDLKey sw;
    } MAPA[] = {
        {HW_BTN_UP, SW_BTN_UP},
        {HW_BTN_DOWN, SW_BTN_DOWN},
        {HW_BTN_LEFT, SW_BTN_LEFT},
        {HW_BTN_RIGHT, SW_BTN_RIGHT},
        {HW_BTN_A, SW_BTN_A},
        {HW_BTN_B, SW_BTN_B},
        {HW_BTN_X, SW_BTN_X},
        {HW_BTN_Y, SW_BTN_Y},
        {HW_BTN_L1, SW_BTN_L1},
        {HW_BTN_R1, SW_BTN_R1},
        {HW_BTN_L2, SW_BTN_L2},
        {HW_BTN_R2, SW_BTN_R2},
        {HW_BTN_SELECT, SW_BTN_SELECT},
        {HW_BTN_START, SW_BTN_START},
        {HW_BTN_MENU, SW_BTN_MENU},
    };
    if (codigo == HW_BTN_VOLUME_UP)
        return HW_VOL_MAIS;
    if (codigo == HW_BTN_VOLUME_DOWN)
        return HW_VOL_MENOS;
    if (codigo == HW_BTN_POWER)
        return HW_POWER;
    for (size_t i = 0; i < sizeof(MAPA) / sizeof(MAPA[0]); i++)
        if (MAPA[i].hw == codigo) {
            *tecla = MAPA[i].sw;
            return HW_BOTAO;
        }
    return HW_OUTRO;
}
