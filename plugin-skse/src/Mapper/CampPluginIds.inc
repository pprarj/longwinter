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
#define LW_GLOB_LEDGER_STAMINA 0x886
#define LW_GLOB_LEDGER_HEAL_RATE 0x88F
#define LW_GLOB_VERSION 0x882

// O efeito de exibicao de cada estagio (D170): a habilidade e o efeito.
#define LW_STAGE_SPELL_MORTE 0x891
#define LW_STAGE_EFFECT_MORTE 0x890
#define LW_STAGE_SPELL_HIPOTERMIA 0x893
#define LW_STAGE_EFFECT_HIPOTERMIA 0x892
#define LW_STAGE_SPELL_CONGELANDO 0x895
#define LW_STAGE_EFFECT_CONGELANDO 0x894
#define LW_STAGE_SPELL_COMFRIO 0x897
#define LW_STAGE_EFFECT_COMFRIO 0x896
#define LW_STAGE_SPELL_FRESCO 0x899
#define LW_STAGE_EFFECT_FRESCO 0x898
#define LW_STAGE_SPELL_QUENTE 0x89B
#define LW_STAGE_EFFECT_QUENTE 0x89A
#define LW_STAGE_SPELL_SUPERAQUECIDO 0x89D
#define LW_STAGE_EFFECT_SUPERAQUECIDO 0x89C
#define LW_STAGE_SPELL_EXAUSTAO 0x89F
#define LW_STAGE_EFFECT_EXAUSTAO 0x89E
#define LW_STAGE_SPELL_DESMAIO 0x8A1
#define LW_STAGE_EFFECT_DESMAIO 0x8A0

// Os efeitos de condicao (D177): congelamento, molhado, divida.
#define LW_COND_SPELL_FROSTBITE 0x8B3
#define LW_COND_EFFECT_FROSTBITE 0x8B2
#define LW_COND_SPELL_WET 0x8B5
#define LW_COND_EFFECT_WET 0x8B4
#define LW_COND_SPELL_DEBT 0x8B7
#define LW_COND_EFFECT_DEBT 0x8B6

// CSF (Fase 8, D138): o plugin e os perks. So existe se o plugin CSF estiver carregado.
#define LW_CSF_PLUGIN_NAME "Longwinter_CSF.esp"
#define LW_GLOB_CSF_SURVIVAL_LEVEL 0x800
#define LW_GLOB_CSF_SURVIVAL_PROGRESS 0x801
#define LW_GLOB_CSF_SURVIVAL_PERKPOINTS 0x802
#define LW_GLOB_CSF_SURVIVAL_LEGENDARY 0x803
#define LW_GLOB_CSF_CAMPING_LEVEL 0x804
#define LW_GLOB_CSF_CAMPING_PROGRESS 0x805
#define LW_GLOB_CSF_CAMPING_PERKPOINTS 0x806
#define LW_GLOB_CSF_CAMPING_LEGENDARY 0x807
#define LW_PERK_SURVIVALTENACITY 0x810
#define LW_PERK_SURVIVALSEALING 0x811
#define LW_PERK_SURVIVALWARMSIP 0x812
#define LW_PERK_CAMPINGHEARTH 0x813
#define LW_PERK_CAMPINGREST 0x814
#define LW_PERK_CAMPINGCONJURE 0x815

// MCM quest (Fase 9C, corrige 9B - SKI_ConfigBase host)
#define LW_MCM_QUEST 0x883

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

// O blueprint (Fase 10G, D155): as bases das silhuetas.
#define LW_GHOST_TENT_BASICA 0x887
#define LW_GHOST_TENT_AVANCADA 0x888
#define LW_GHOST_TENT_ESPECIAL 0x889
#define LW_GHOST_STATION_ALCHEMY 0x88A
#define LW_GHOST_STATION_COOKING 0x88B
#define LW_GHOST_STATION_TANNING 0x88C
#define LW_GHOST_STATION_GRINDSTONE 0x88D
#define LW_GHOST_CAMPFIRE 0x88E

// Fase 10G etapa C (D173, D175): o saco da tenda e a licao de uma vez por save.
#define LW_CAMP_BEDROLL 0x8A2
#define LW_GLOB_CAMP_TAUGHT 0x8A3
