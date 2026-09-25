// CampPluginIds.inc - GERADO por Dev/Python/lw_plugin.py. Nao edite.

// O nucleo, e os poderes. O acampamento mora no nucleo (Q6).
#define LW_CORE_PLUGIN_NAME "Longwinter_Core.esp"
#define LW_CAMP_PLUGIN_NAME LW_CORE_PLUGIN_NAME
#define LW_CAMP_POWER_PITCH 0x801
#define LW_CAMP_POWER_BREAK 0x802

// O descanso (Fase 3b): a magia que a DLL conjura, e o efeito que ela le.
#define LW_REST_SPELL 0x849
#define LW_REST_EFFECT 0x848

// As consequencias (Fase 4): o par do canal CastTime e o estado que
// sobrevive ao save - a divida, o marcador e o total de cada ledger.
#define LW_GLOB_CASTTIME_MULT 0x84A
#define LW_GLOB_CASTTIME_OFFSET 0x84B
#define LW_GLOB_STATE_DEBT 0x84C
#define LW_GLOB_STATE_FROSTBITE 0x84D
#define LW_GLOB_LEDGER_HEALTH 0x84E
#define LW_GLOB_LEDGER_MAGICKA 0x84F
#define LW_GLOB_LEDGER_SPEED 0x850
#define LW_GLOB_LEDGER_WEAPON_RIGHT 0x851
#define LW_GLOB_LEDGER_WEAPON_LEFT 0x852
#define LW_GLOB_LEDGER_BOW 0x853
#define LW_GLOB_LEDGER_SPEED_REFRESH 0x854

// As magias (Fase 5): o estado do abrigo conjurado que sobrevive ao save
// (D079, D099) - a hora de jogo da colocacao e os 24 bits baixos do FormID
// de cada referencia criada. Um float tem 24 bits de mantissa, entao um
// inteiro ate 2^24 passa por ele EXATO; nao troque por outro formato.
#define LW_GLOB_CONJURED_MENOR_AT 0x87C
#define LW_GLOB_CONJURED_MENOR_TENT 0x87D
#define LW_GLOB_CONJURED_MAIOR_AT 0x87E
#define LW_GLOB_CONJURED_MAIOR_TENT 0x87F
#define LW_GLOB_CONJURED_MAIOR_BED 0x880
#define LW_GLOB_CONJURED_MAIOR_FIRE 0x881
#define LW_CONJURED_BEDROLL 0x87B
