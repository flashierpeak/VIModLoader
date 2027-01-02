#pragma once
#include "vise_core.h"
#include "vise_gameui.h"

// Pecas do fork (Etapa 2). Tudo o que e nosso fica nos arquivos etapa2_*.
namespace vp {
namespace pe {

struct Etapa2Own { ViseOwn own; const char* option; };
extern const Etapa2Own kEtapa2Own[];
extern const int kEtapa2OwnCount;
bool etapa2_offered(int i);
bool etapa2_on(const char* name);  // ligada no scripts/etapa2.ini? (sem arquivo: tudo ligado)
void etapa2_phone_fill(ViseGameUi* t);
void etapa2_frame();               // uma vez por quadro, na vez dos mods do VISE

}
}
