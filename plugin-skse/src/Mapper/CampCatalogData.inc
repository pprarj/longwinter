// CampCatalogData.inc - GERADO por Dev/Python/lw_plugin.py (repositorio
// privado). Nao edite: rode o gerador, que reescreve este arquivo e o
// Longwinter_Core.esp juntos. Uma linha por kit do plugin.
//
// { editor_id do kit, id local do kit (MISC), id local do que se monta
//   (ACTI para a tenda desde a 10G C, FURN para a estacao), tipo, grau,
//   material, estacao, permanente, peso, conforto, entrada em graus (D191),
//   e so na tenda: escala da ref, sacos e valor do kit (D244, D247, D249),
//   o ACTI e a silhueta do modelo proprio (Fase 12 E, D276) }

{ "LW_KitTentBasicaEncerada", 0x830, 0x810, CampPieceKind::Tent, ShelterGrade::Basica, ShelterMaterial::Encerada, StationKind::None, true, 20.0f, 4.0f, 0.0f, 1.0f, 1, 60, 0x914, 0x91C },
{ "LW_KitTentBasicaForrada", 0x831, 0x811, CampPieceKind::Tent, ShelterGrade::Basica, ShelterMaterial::Forrada, StationKind::None, true, 22.0f, 5.0f, 0.0f, 1.0f, 1, 80, 0x915, 0x920 },
{ "LW_KitTentAvancadaEncerada", 0x832, 0x812, CampPieceKind::Tent, ShelterGrade::Avancada, ShelterMaterial::Encerada, StationKind::None, true, 34.0f, 6.0f, 0.0f, 1.3f, 2, 150, 0x916, 0x91D },
{ "LW_KitTentAvancadaForrada", 0x833, 0x813, CampPieceKind::Tent, ShelterGrade::Avancada, ShelterMaterial::Forrada, StationKind::None, true, 38.0f, 7.0f, 0.0f, 1.3f, 2, 200, 0x917, 0x921 },
{ "LW_KitTentEspecialEncerada", 0x834, 0x814, CampPieceKind::Tent, ShelterGrade::Especial, ShelterMaterial::Encerada, StationKind::None, true, 45.0f, 8.0f, 0.0f, 1.5f, 4, 300, 0x918, 0x91E },
{ "LW_KitTentEspecialForrada", 0x835, 0x815, CampPieceKind::Tent, ShelterGrade::Especial, ShelterMaterial::Forrada, StationKind::None, true, 50.0f, 9.0f, 0.0f, 1.5f, 4, 400, 0x919, 0x922 },
{ "LW_KitTentImprovisadaSimples", 0x8EC, 0x8EB, CampPieceKind::Tent, ShelterGrade::Improvisada, ShelterMaterial::Simples, StationKind::None, false, 8.0f, 2.0f, 0.0f, 1.0f, 1, 15, 0x91A, 0x91B },
{ "LW_KitStationAlchemyPerm", 0x840, 0x820, CampPieceKind::Station, ShelterGrade::None, ShelterMaterial::Encerada, StationKind::Alchemy, true, 10.0f, 2.0f, 0.0f },
{ "LW_KitStationAlchemyDisp", 0x841, 0x821, CampPieceKind::Station, ShelterGrade::None, ShelterMaterial::Encerada, StationKind::Alchemy, false, 3.0f, 2.0f, 0.0f },
{ "LW_KitStationCookingPerm", 0x842, 0x822, CampPieceKind::Station, ShelterGrade::None, ShelterMaterial::Encerada, StationKind::Cooking, true, 6.0f, 3.0f, 0.0f },
{ "LW_KitStationCookingDisp", 0x843, 0x823, CampPieceKind::Station, ShelterGrade::None, ShelterMaterial::Encerada, StationKind::Cooking, false, 2.0f, 3.0f, 0.0f },
{ "LW_KitStationTanningPerm", 0x844, 0x824, CampPieceKind::Station, ShelterGrade::None, ShelterMaterial::Encerada, StationKind::Tanning, true, 8.0f, 2.0f, 0.0f },
{ "LW_KitStationTanningDisp", 0x845, 0x825, CampPieceKind::Station, ShelterGrade::None, ShelterMaterial::Encerada, StationKind::Tanning, false, 3.0f, 2.0f, 0.0f },
{ "LW_KitStationGrindstonePerm", 0x846, 0x826, CampPieceKind::Station, ShelterGrade::None, ShelterMaterial::Encerada, StationKind::Grindstone, true, 12.0f, 1.0f, 0.0f },
{ "LW_KitStationGrindstoneDisp", 0x847, 0x827, CampPieceKind::Station, ShelterGrade::None, ShelterMaterial::Encerada, StationKind::Grindstone, false, 4.0f, 1.0f, 0.0f },
{ "LW_KitStationWorkbenchPerm", 0x90D, 0x828, CampPieceKind::Station, ShelterGrade::None, ShelterMaterial::Encerada, StationKind::Workbench, true, 14.0f, 1.0f, 0.0f },
{ "LW_KitStationWorkbenchDisp", 0x90E, 0x829, CampPieceKind::Station, ShelterGrade::None, ShelterMaterial::Encerada, StationKind::Workbench, false, 5.0f, 1.0f, 0.0f },
{ "LW_KitCampfire", 0x8C1, 0x8C2, CampPieceKind::Campfire, ShelterGrade::None, ShelterMaterial::Encerada, StationKind::None, false, 1.0f, 0.0f, 0.0f },
