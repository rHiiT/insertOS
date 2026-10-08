// Utilidades de src/common (arquivos, texto, log) que as rotinas do sistema
// usadas pelo sistema.c precisam: as mesmas que o keymon compila. O codigo e
// do Onion e segue as regras dele (so -Wall), entao os avisos extras do
// launcher ficam desligados aqui, e so aqui.
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wtype-limits"
#pragma GCC diagnostic ignored "-Wdiscarded-qualifiers"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-result"

#include "utils/file.c"
#include "utils/log.c"
#include "utils/str.c"
