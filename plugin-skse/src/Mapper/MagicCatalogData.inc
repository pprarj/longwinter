// MagicCatalogData.inc - GERADO por Dev/Python/lw_plugin.py (repositorio
// privado). Nao edite: rode o gerador, que reescreve este arquivo e o
// Longwinter_Core.esp juntos.
//
// LW_MAGIC_CATALOG: { editor_id da magia, id local do efeito (MGEF), da
//   magia (SPEL), do tomo (BOOK), linha, degrau }. Na linha Shelter o degrau
//   diz o tipo: Adepto e o Menor, None (Mestre) e o Maior.
// LW_CONJURED_CATALOG: { tipo, tenda (STAT), cama (FURN, 0 = sem), fogueira
//   vanilla?, grau, material, GLOB da hora, da tenda, da cama, da fogueira
//   (0 = sem) }.

#ifdef LW_MAGIC_CATALOG
{ "LW_SpellSkinNovice", 0x855, 0x861, 0x86D, MagicLine::Skin, MagicTier::Novato },
{ "LW_SpellSkinApprentice", 0x856, 0x862, 0x86E, MagicLine::Skin, MagicTier::Aprendiz },
{ "LW_SpellSkinAdept", 0x857, 0x863, 0x86F, MagicLine::Skin, MagicTier::Adepto },
{ "LW_SpellWindNovice", 0x858, 0x864, 0x870, MagicLine::Wind, MagicTier::Novato },
{ "LW_SpellWindApprentice", 0x859, 0x865, 0x871, MagicLine::Wind, MagicTier::Aprendiz },
{ "LW_SpellWindAdept", 0x85A, 0x866, 0x872, MagicLine::Wind, MagicTier::Adepto },
{ "LW_SpellSootheNovice", 0x85B, 0x867, 0x873, MagicLine::Soothe, MagicTier::Novato },
{ "LW_SpellSootheApprentice", 0x85C, 0x868, 0x874, MagicLine::Soothe, MagicTier::Aprendiz },
{ "LW_SpellSootheAdept", 0x85D, 0x869, 0x875, MagicLine::Soothe, MagicTier::Adepto },
{ "LW_SpellDrink", 0x85E, 0x86A, 0x876, MagicLine::Drink, MagicTier::Aprendiz },
{ "LW_SpellShelterMenor", 0x85F, 0x86B, 0x877, MagicLine::Shelter, MagicTier::Adepto },
{ "LW_SpellShelterMaior", 0x860, 0x86C, 0x878, MagicLine::Shelter, MagicTier::None },
{ "LW_SpellWard", 0x92B, 0x92C, 0x92D, MagicLine::Ward, MagicTier::Aprendiz },
{ "LW_SpellDry", 0x92E, 0x92F, 0x930, MagicLine::Dry, MagicTier::Novato },
#endif

#ifdef LW_CONJURED_CATALOG
{ ConjuredShelter::Menor, 0x879, 0x000, false, ShelterGrade::Avancada, ShelterMaterial::Encerada, 0x87C, 0x87D, 0x000, 0x000 },
{ ConjuredShelter::Maior, 0x87A, 0x87B, true, ShelterGrade::Especial, ShelterMaterial::Encerada, 0x87E, 0x87F, 0x880, 0x881 },
#endif
