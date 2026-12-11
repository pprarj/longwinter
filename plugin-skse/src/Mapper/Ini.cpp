#include "Mapper/Ini.h"
#include "Mapper/KeyNames.h"
#include "Mapper/Food.h"

#include "Apply/Faint.h"
#include "Mapper/Clothing.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <limits>

namespace Longwinter::Mapper
{
    namespace
    {
        std::string_view Trim(std::string_view text)
        {
            while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) {
                text.remove_prefix(1);
            }
            while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) {
                text.remove_suffix(1);
            }
            return text;
        }

        std::string Lower(std::string_view text)
        {
            std::string out(text);
            std::transform(out.begin(), out.end(), out.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return out;
        }

        std::string Key(std::string_view section, std::string_view key)
        {
            return Lower(section) + "." + Lower(key);
        }

        std::optional<float> ParseFloat(std::string_view text)
        {
            text = Trim(text);
            float value = 0.0f;
            const auto* begin = text.data();
            const auto* end = text.data() + text.size();
            const auto [ptr, ec] = std::from_chars(begin, end, value);
            if (ec != std::errc{} || ptr != end || !std::isfinite(value)) {
                return std::nullopt;
            }
            return value;
        }

        // Tabela declarativa: secao, chave, e onde o valor cai. Acrescentar
        // um parametro ao .ini e acrescentar uma linha aqui.
        struct FloatBinding
        {
            std::string_view section;
            std::string_view key;
            float MapperParams::* mapper = nullptr;
            float Engine::Thermal::ThermalParams::* thermal = nullptr;
            // Para campo dentro de struct aninhada (ShelterValues), que
            // ponteiro-para-membro nao alcanca.
            float* (*nested)(MapperParams&) = nullptr;
            float Apply::ConsequenceParams::* consequence = nullptr;
        };

        using MP = MapperParams;
        using TP = Engine::Thermal::ThermalParams;
        using CP = Apply::ConsequenceParams;

        const FloatBinding kFloats[] = {
            { "Roupa", "fPesoCorpo", &MP::peso_corpo },
            { "Roupa", "fPesoCabeca", &MP::peso_cabeca },
            { "Roupa", "fPesoMaos", &MP::peso_maos },
            { "Roupa", "fPesoPes", &MP::peso_pes },
            { "Agua", "fAguaBase", &MP::agua_base },
            { "Agua", "fAguaAmplitudeNeve", &MP::agua_amplitude_neve },
            { "Celula", "fInteriorHabitado", &MP::interior_habitado },
            { "Celula", "fInteriorBrando", &MP::interior_brando },
            { "Celula", "fInteriorFrio", &MP::interior_frio },
            { "Celula", "fInteriorMinaQuente", &MP::interior_mina_quente },
            { "Celula", "fInteriorPadrao", &MP::interior_padrao },
            { "Celula", "fLuzAmplitude", &MP::luz_amplitude },
            { "Celula", "fExteriorAmeno", &MP::exterior_ameno },
            { "Celula", "fCalorRegiaoVulcanica", &MP::calor_regiao_vulcanica },
            { "Celula", "fCalorTermas", &MP::calor_termas },
            { "Celula", "fEscalaCalorRegional", &MP::escala_calor_regional },
            { "Celula", "fAguaVulcanica", &MP::agua_vulcanica },
            { "Celula", "fExteriorAmplitudeNeve", &MP::exterior_amplitude_neve },
            { "Celula", "fTempoNeve", &MP::tempo_neve },
            { "Celula", "fTempoChuva", &MP::tempo_chuva },
            { "Celula", "fTempoAgradavel", &MP::tempo_agradavel },
            { "Celula", "fNoite", &MP::noite },
            { "Celula", "fHoraNoiteInicio", &MP::hora_noite_inicio },
            { "Celula", "fHoraNoiteFim", &MP::hora_noite_fim },
            { "Celula", "fVentoMax", &MP::vento_max },
            { "Celula", "fNoiteLimpa", &MP::noite_limpa },
            { "Celula", "fSolDia", &MP::sol_dia },
            { "Celula", "fSolVentoAnula", &MP::sol_vento_anula },
            { "Celula", "fTetoNeve", &MP::teto_neve },
            { "Celula", "fTetoNeveRegiao", &MP::teto_neve_regiao },
            { "Celula", "fTetoNeveRegiaoFracao", &MP::teto_neve_regiao_fracao },
            { "Celula", "fTetoChuva", &MP::teto_chuva },
            { "Celula", "fChuvaAmenaFracao", &MP::chuva_amena_fracao },
            { "Celula", "fChuvaAmenaMinutos", &MP::chuva_amena_minutos },
            { "Celula", "fTetoChuvaAmeno", &MP::teto_chuva_ameno },
            { "Celula", "fUmidadeAmenaPeso", &MP::umidade_amena_peso },
            { "Celula", "fAguaInteiraInicio", &MP::agua_inteira_inicio }, // D337
            { "Celula", "fAguaInteiraPlena", &MP::agua_inteira_plena },
            { "Celula", "fNeveChaoTeto", &MP::neve_chao_teto },
            { "Celula", "fNeveChaoInicio", &MP::neve_chao_inicio },
            { "Celula", "fNeveChaoCheio", &MP::neve_chao_cheio },
            { "Celula", "fMarGeladoTeto", &MP::mar_gelado_teto },
            { "Celula", "fMarAbertoInicio", &MP::mar_aberto_inicio },
            { "Celula", "fMarAbertoCheio", &MP::mar_aberto_cheio },
            { "Celula", "fGeloFlutuanteCheio", &MP::gelo_flutuante_cheio },
            { "Celula", "fGeloFlutuanteRaioMetros", &MP::gelo_flutuante_raio_metros },
            { "Celula", "fRelaxamentoPorSegundo", &MP::celula_relaxamento_por_segundo },
            { "Umidade", "fMolharChuva", &MP::molhar_chuva },
            { "Umidade", "fMolharNeve", &MP::molhar_neve },
            { "Umidade", "fSecar", &MP::secar },
            { "Umidade", "fSecarVedacaoFreio", &MP::secar_vedacao_freio },
            { "Umidade", "fSecarPorCalor", &MP::secar_por_calor },
            { "Umidade", "fSecarFrioInicio", &MP::secar_frio_inicio },
            { "Umidade", "fSecarFrioPleno", &MP::secar_frio_pleno },
            { "Umidade", "fSecarFrioMinimo", &MP::secar_frio_minimo },
            { "Umidade", "fSecarVento", &MP::secar_vento },
            { "Umidade", "fSecarSol", &MP::secar_sol },
            { "Umidade", "fSecarInterior", &MP::secar_interior },
            { "Umidade", "fSecarChuvaAr", &MP::secar_chuva_ar },
            { "Umidade", "fSecarNeveAr", &MP::secar_neve_ar },
            { "Umidade", "fNeveUmidaAcima", &MP::neve_umida_acima },
            { "Umidade", "fNeveSecaAbaixo", &MP::neve_seca_abaixo },
            { "Umidade", "fNeveSecaFator", &MP::neve_seca_fator },
            { "Umidade", "fTetoNeveMolhado", &MP::teto_neve_molhado }, // D342
            { "Umidade", "fNivelUmido", &MP::nivel_umido },
            { "Umidade", "fNivelMolhado", &MP::nivel_molhado },
            { "Umidade", "fNivelEncharcado", &MP::nivel_encharcado },
            { "Umidade", "fNivelHisterese", &MP::nivel_histerese },
            { "Umidade", "fAguaPesFundo", &MP::agua_pes_fundo },
            { "Umidade", "fAguaPernasFundo", &MP::agua_pernas_fundo },
            { "Umidade", "fAguaTroncoFundo", &MP::agua_tronco_fundo },
            { "Umidade", "fAguaCabecaFundo", &MP::agua_cabeca_fundo },
            { "Umidade", "fAguaPesTeto", &MP::agua_pes_teto },
            { "Umidade", "fAguaPernasTeto", &MP::agua_pernas_teto },
            { "Umidade", "fAguaTroncoTeto", &MP::agua_tronco_teto },
            { "Umidade", "fAguaCabecaTeto", &MP::agua_cabeca_teto },
            { "Umidade", "fAguaPesTaxa", &MP::agua_pes_taxa },
            { "Umidade", "fAguaPernasTaxa", &MP::agua_pernas_taxa },
            { "Umidade", "fAguaTroncoTaxa", &MP::agua_tronco_taxa },
            { "Umidade", "fAguaCabecaTaxa", &MP::agua_cabeca_taxa },
            { "Atividade", "fAndar", &MP::atividade_andar },
            { "Atividade", "fCorrer", &MP::atividade_correr },
            { "Atividade", "fDisparar", &MP::atividade_disparar },
            { "Atividade", "fCombate", &MP::atividade_combate },
            { "Atividade", "fNadar", &MP::atividade_nadar },
            { "Calor", "fGrande", &MP::calor_grande },
            { "Calor", "fLava", &MP::calor_lava },
            { "Calor", "fMedio", &MP::calor_medio },
            { "Calor", "fPequeno", &MP::calor_pequeno },
            { "Calor", "fOutro", &MP::calor_outro },
            { "Calor", "fRaioBuscaMetros", &MP::raio_busca_metros },
            { "Abrigo", "fImprovisadaPiso", nullptr, nullptr, [](MP& p) { return &p.abrigo_improvisada.piso; } },
            { "Abrigo", "fImprovisadaRaioMetros", nullptr, nullptr, [](MP& p) { return &p.abrigo_improvisada.raio_metros; } },
            { "Abrigo", "fImprovisadaFrenteMetros", nullptr, nullptr, [](MP& p) { return &p.abrigo_improvisada.frente_metros; } },
            { "Abrigo", "fImprovisadaLadoMetros", nullptr, nullptr, [](MP& p) { return &p.abrigo_improvisada.lado_metros; } },
            { "Abrigo", "fBasicaPiso", nullptr, nullptr, [](MP& p) { return &p.abrigo_basica.piso; } },
            { "Abrigo", "fBasicaRaioMetros", nullptr, nullptr, [](MP& p) { return &p.abrigo_basica.raio_metros; } },
            { "Abrigo", "fBasicaFrenteMetros", nullptr, nullptr, [](MP& p) { return &p.abrigo_basica.frente_metros; } },
            { "Abrigo", "fBasicaLadoMetros", nullptr, nullptr, [](MP& p) { return &p.abrigo_basica.lado_metros; } },
            { "Abrigo", "fAvancadaPiso", nullptr, nullptr, [](MP& p) { return &p.abrigo_avancada.piso; } },
            { "Abrigo", "fAvancadaRaioMetros", nullptr, nullptr, [](MP& p) { return &p.abrigo_avancada.raio_metros; } },
            { "Abrigo", "fAvancadaFrenteMetros", nullptr, nullptr, [](MP& p) { return &p.abrigo_avancada.frente_metros; } },
            { "Abrigo", "fAvancadaLadoMetros", nullptr, nullptr, [](MP& p) { return &p.abrigo_avancada.lado_metros; } },
            { "Abrigo", "fEspecialPiso", nullptr, nullptr, [](MP& p) { return &p.abrigo_especial.piso; } },
            { "Abrigo", "fEspecialRaioMetros", nullptr, nullptr, [](MP& p) { return &p.abrigo_especial.raio_metros; } },
            { "Abrigo", "fEspecialFrenteMetros", nullptr, nullptr, [](MP& p) { return &p.abrigo_especial.frente_metros; } },
            { "Abrigo", "fEspecialLadoMetros", nullptr, nullptr, [](MP& p) { return &p.abrigo_especial.lado_metros; } },
            { "Abrigo", "fEnceradaDeslocaPiso", nullptr, nullptr, [](MP& p) { return &p.material_encerada.piso_desloca; } },
            { "Abrigo", "fEnceradaBarraChuva", nullptr, nullptr, [](MP& p) { return &p.material_encerada.barra_chuva; } },
            { "Abrigo", "fEnceradaSecar", nullptr, nullptr, [](MP& p) { return &p.material_encerada.secar; } },
            { "Abrigo", "fEnceradaRetemSol", nullptr, nullptr, [](MP& p) { return &p.material_encerada.retem_sol; } },
            { "Abrigo", "fForradaDeslocaPiso", nullptr, nullptr, [](MP& p) { return &p.material_forrada.piso_desloca; } },
            { "Abrigo", "fForradaBarraChuva", nullptr, nullptr, [](MP& p) { return &p.material_forrada.barra_chuva; } },
            { "Abrigo", "fForradaSecar", nullptr, nullptr, [](MP& p) { return &p.material_forrada.secar; } },
            { "Abrigo", "fForradaRetemSol", nullptr, nullptr, [](MP& p) { return &p.material_forrada.retem_sol; } },
            { "Abrigo", "fSimplesDeslocaPiso", nullptr, nullptr, [](MP& p) { return &p.material_simples.piso_desloca; } },
            { "Abrigo", "fSimplesBarraChuva", nullptr, nullptr, [](MP& p) { return &p.material_simples.barra_chuva; } },
            { "Abrigo", "fSimplesSecar", nullptr, nullptr, [](MP& p) { return &p.material_simples.secar; } },
            { "Abrigo", "fSimplesRetemSol", nullptr, nullptr, [](MP& p) { return &p.material_simples.retem_sol; } },
            { "Abrigo", "fEnceradaVedaVento", nullptr, nullptr, [](MP& p) { return &p.material_encerada.veda_vento; } },
            { "Abrigo", "fForradaVedaVento", nullptr, nullptr, [](MP& p) { return &p.material_forrada.veda_vento; } },
            { "Abrigo", "fSimplesVedaVento", nullptr, nullptr, [](MP& p) { return &p.material_simples.veda_vento; } },
            { "Abrigo", "fSolBasico", &MP::sol_basico },
            { "Abrigo", "fSolIntermediario", &MP::sol_intermediario },
            { "Abrigo", "fSolRealista", &MP::sol_realista },
            { "Acampamento", "fGrupoRaioMetros", &MP::grupo_raio_metros },
            { "Acampamento", "fFogueiraExistenteMetros", &MP::fogueira_existente_metros }, // D328
            { "Acampamento", "fLenhaFogueira", &MP::fogueira_lenha },
            { "Acampamento", "fLenhaAcender", &MP::fogueira_lenha_acender },
            { "Acampamento", "fFogueiraQueimaHoras", &MP::fogueira_queima_horas },
            { "Acampamento", "fFogueiraSomeDias", &MP::fogueira_some_dias },
            { "Acampamento", "fPanelaRaioFogueira", &MP::fogueira_panela_raio_metros },
            { "Acampamento", "fRaioMetros", &MP::acampamento_raio_metros },
            { "Acampamento", "fFogueiraFolgaMetros", &MP::acampamento_fogueira_folga_metros },
            { "Acampamento", "fEstacaoFolgaMetros", &MP::acampamento_estacao_folga_metros },
            { "Acampamento", "fPanelaRecolherMetros", &MP::fogueira_panela_recolher_metros }, // D273
            { "Acampamento", "fPanelaRecuoMetros", &MP::fogueira_panela_recuo_metros },       // D301
            { "Acampamento", "fLuzAlturaMetros", &MP::luz_altura_metros },                    // D271
            { "Acampamento", "fEstacaoPassoMetros", &MP::acampamento_estacao_passo_metros },
            { "Acampamento", "fSemTendaMetros", &MP::acampamento_sem_tenda_metros },
            { "Acampamento", "fBlueprintDistanciaMetros", &MP::blueprint_distancia_metros },
            { "Acampamento", "fRodaRaio", &MP::roda_raio_px },
            { "Acampamento", "fBlueprintDistanciaMaximaMetros", &MP::blueprint_distancia_maxima_metros },
            { "Acampamento", "fPegadaFogueiraMetros", &MP::blueprint_pegada_fogueira_metros },
            { "Acampamento", "fPegadaEstacaoMetros", &MP::blueprint_pegada_estacao_metros },
            { "Acampamento", "fInclinacaoMaximaGraus", &MP::blueprint_inclinacao_maxima_graus },
            { "Acampamento", "fObstaculoMetros", &MP::blueprint_obstaculo_metros },
            { "Acampamento", "fPortaDesnivelMetros", &MP::blueprint_porta_desnivel_metros }, // D305
            { "Acampamento", "fGiroGrausPorSegundo", &MP::blueprint_giro_graus_por_segundo },
            { "Acampamento", "fConfortoFogueira", &MP::conforto_fogueira },
            { "Acampamento", "fSegundosPorPontoConforto", &MP::segundos_por_ponto_de_conforto },
            { "Acampamento", "fDescansoGanho", &MP::descanso_ganho_por_segundo },
            { "Magia", "fPeleNovato", nullptr, nullptr, [](MP& p) { return &p.magia_pele.novato; } },
            { "Magia", "fPeleAprendiz", nullptr, nullptr, [](MP& p) { return &p.magia_pele.aprendiz; } },
            { "Magia", "fPeleAdepto", nullptr, nullptr, [](MP& p) { return &p.magia_pele.adepto; } },
            { "Magia", "fVentoNovato", nullptr, nullptr, [](MP& p) { return &p.magia_vento.novato; } },
            { "Magia", "fVentoAprendiz", nullptr, nullptr, [](MP& p) { return &p.magia_vento.aprendiz; } },
            { "Magia", "fVentoAdepto", nullptr, nullptr, [](MP& p) { return &p.magia_vento.adepto; } },
            { "Magia", "fVentoSeguraNovato", nullptr, nullptr, [](MP& p) { return &p.magia_vento_segura_fracao.novato; } },     // D338
            { "Magia", "fVentoSeguraAprendiz", nullptr, nullptr, [](MP& p) { return &p.magia_vento_segura_fracao.aprendiz; } },
            { "Magia", "fVentoSeguraAdepto", nullptr, nullptr, [](MP& p) { return &p.magia_vento_segura_fracao.adepto; } },
            { "Magia", "fAlivioNovato", nullptr, nullptr, [](MP& p) { return &p.magia_alivio.novato; } },
            { "Magia", "fAlivioAprendiz", nullptr, nullptr, [](MP& p) { return &p.magia_alivio.aprendiz; } },
            { "Magia", "fAlivioAdepto", nullptr, nullptr, [](MP& p) { return &p.magia_alivio.adepto; } },
            { "Magia", "fAlivioRebote", &MP::magia_alivio_rebote },
            { "Magia", "fAlivioRecarga", &MP::magia_alivio_recarga },
            { "Magia", "fBebida", &MP::magia_bebida },
            { "Magia", "fAbrigoMenorHoras", &MP::magia_abrigo_menor_horas },
            { "Magia", "fAbrigoMaiorHoras", &MP::magia_abrigo_maior_horas },
            { "Magia", "fConjuradoDistanciaMetros", &MP::magia_conjurado_distancia_metros }, // D331
            { "Magia", "fConfortoMaior", &MP::magia_conforto_maior },
            // Fase 16 (D286-D290): the wetness spells, fire that dries, Resist Frost.
            { "Magia", "fProtecaoAgua", &MP::magia_protecao_agua },
            { "Magia", "fSecarCusto", &MP::magia_secar_custo },
            { "Magia", "fResistFrioGraus", &MP::magia_resist_frio_graus },
            { "Magia", "fResistFrioTeto", &MP::magia_resist_frio_teto },
            { "Umidade", "fFogoSeca", &MP::fogo_seca },
            { "Umidade", "fFogoSecaPiso", &MP::fogo_seca_piso },
            { "Umidade", "fFogoSecaTrava", &MP::fogo_seca_trava },
            // Fase 15 (D281, D282): hot food and drink.
            { "Comida", "fComidaCalor", &MP::comida_calor },
            { "Comida", "fComidaHoras", &MP::comida_horas },
            { "Comida", "fComidaTetoHoras", &MP::comida_teto_horas },
            { "Comida", "fBebidaCalor", &MP::bebida_calor },
            { "Comida", "fBebidaHoras", &MP::bebida_horas },
            { "Comida", "fBebidaTetoHoras", &MP::bebida_teto_horas },
            { "Comida", "fImpulsoComidaQuente", &MP::comida_impulso_quente },
            { "Comida", "fImpulsoBebidaQuente", &MP::comida_impulso_bebida },
            { "Comida", "fImpulsoAlcool", &MP::comida_impulso_alcool },
            { "Comida", "fImpulsoRefrescante", &MP::comida_impulso_resfriar },
            { "Comida", "fImpulsoTetoCalor", &MP::comida_impulso_teto },
            { "Comida", "fImpulsoPisoRefrescante", &MP::comida_impulso_piso },
            // Fase 8: CSF perks - ligado e valores por perk.
            { "CSF", "fPerkTenacidade", &MP::perk_survival_tenacity },
            { "CSF", "fPerkVedacaoSurv", &MP::perk_survival_sealing },
            { "CSF", "fPerkGoleAquecido", &MP::perk_survival_warm_sip },
            { "CSF", "fPerkRainwise", &MP::perk_rainwise },
            { "CSF", "fPerkTrailCook", &MP::perk_trail_cook },
            { "CSF", "fPerkDryGear", &MP::perk_dry_gear },
            { "CSF", "fPerkSeasonedRest", &MP::perk_seasoned_rest },
            { "CSF", "fPerkFogueira", &MP::perk_camping_hearth },
            { "CSF", "fPerkDescanso", &MP::perk_camping_rest },
            { "CSF", "fPerkAbrigo", &MP::perk_camping_conjure },
            // Fase 17 (D294-D297): the skills rise by playing.
            { "CSF", "fXpPorNivel", &MP::pericia_xp_por_nivel },
            { "CSF", "fXpPorNivelPasso", &MP::pericia_xp_passo },
            { "CSF", "fXpFrioPorMinuto", &MP::pericia_xp_frio_minuto },
            { "CSF", "fXpFrioTetoDia", &MP::pericia_xp_frio_teto_dia },
            { "CSF", "fXpMontar", &MP::pericia_xp_montar },
            { "CSF", "fTravaMontarHoras", &MP::pericia_trava_montar_horas },
            { "CSF", "fXpFogueira", &MP::pericia_xp_fogueira },
            { "CSF", "fTravaFogueiraHoras", &MP::pericia_trava_fogueira_horas },
            { "CSF", "fXpDormir", &MP::pericia_xp_dormir },
            { "Tique", "fSegundos", &MP::tique_segundos },
            { "Tique", "fDeltaMaximo", &MP::tique_delta_maximo },
            { "Modelo", "fTaxaEsfriar", nullptr, &TP::taxa_esfriar },
            { "Modelo", "fTaxaAquecer", nullptr, &TP::taxa_aquecer },
            { "Modelo", "fTaxaCalor", nullptr, &TP::taxa_calor },
            { "Modelo", "fAgravoMolhado", nullptr, &TP::agravo_molhado },
            { "Modelo", "fPerdaPorMolhado", nullptr, &TP::perda_por_molhado },
            { "Modelo", "fPerdaMolhadoCurva", nullptr, &TP::perda_molhado_curva },     // D336
            { "Modelo", "fMolhadoResfriaCalor", nullptr, &TP::molhado_resfria_calor }, // D336
            { "Modelo", "fRoupaNaAgua", nullptr, &TP::roupa_na_agua },
            { "Modelo", "fVolumeLimiar", nullptr, &TP::volume_limiar },
            { "Modelo", "fVolumeFator", nullptr, &TP::volume_fator },
            { "Modelo", "fDividaAcumulo", nullptr, &TP::divida_acumulo_por_grau_segundo },
            { "Modelo", "fDividaDecaimento", nullptr, &TP::divida_decaimento_por_segundo },
            { "Modelo", "fCalorQuedaPorDistancia", nullptr, &TP::calor_queda_por_distancia },
            { "Modelo", "fTetoFogo", nullptr, &TP::teto_fogo },
            { "Modelo", "fCalorRetidoMaximo", nullptr, &TP::calor_retido_maximo },
            { "Modelo", "fCalorRetidoMeia", nullptr, &TP::calor_retido_meia },
            { "Modelo", "fDescansoBonusAquecer", nullptr, &TP::descanso_bonus_aquecer },
            { "Modelo", "fDescansoReducaoDivida", nullptr, &TP::descanso_reducao_divida },
            { "Modelo", "fIsolamentoTeto", nullptr, &TP::isolamento_teto },
            { "Modelo", "fExtremoInicio", nullptr, &TP::extremo_inicio },
            { "Modelo", "fExtremoPleno", nullptr, &TP::extremo_pleno },
            { "Modelo", "fExtremoAlvo", nullptr, &TP::extremo_alvo },
            { "Modelo", "fExtremoFreio", nullptr, &TP::extremo_freio },
            { "Modelo", "fMolhadoSemRecuperar", nullptr, &TP::molhado_sem_recuperar },
            { "Modelo", "fMolhadoFrioLimiar", nullptr, &TP::molhado_frio_limiar },
            { "Modelo", "fMolhadoCalorLimiar", nullptr, &TP::molhado_calor_limiar },
            { "Modelo", "fCustoSecarMaximo", nullptr, &TP::custo_secar_maximo },
            { "Modelo", "fCustoSecarMeia", nullptr, &TP::custo_secar_meia },
            { "Modelo", "fChoqueNado", nullptr, &TP::choque_nado },
            { "Modelo", "fEsfriarAguaGelida", nullptr, &TP::esfriar_agua_gelida },
            { "Modelo", "fEsfriarAguaGelidaPlena", nullptr, &TP::esfriar_agua_gelida_plena },
            { "Consequencias", "fDanoCongelando", nullptr, nullptr, nullptr, &CP::dano_congelando_por_segundo },
            { "Consequencias", "fDanoHipotermia", nullptr, nullptr, nullptr, &CP::dano_hipotermia_por_segundo },
            { "Consequencias", "fDanoPisoVida", nullptr, nullptr, nullptr, &CP::dano_frio_piso_vida },
            { "Consequencias", "fDanoPisoMargem", nullptr, nullptr, nullptr, &CP::dano_frio_piso_margem },
            { "Consequencias", "fCongelamentoPenalidadeVida", nullptr, nullptr, nullptr, &CP::congelamento_penalidade_vida },
            { "Consequencias", "fMagickaFrioInicio", nullptr, nullptr, nullptr, &CP::magicka_frio_inicio },
            { "Consequencias", "fMagickaFrioPleno", nullptr, nullptr, nullptr, &CP::magicka_frio_pleno },
            { "Consequencias", "fMagickaFrioMaximo", nullptr, nullptr, nullptr, &CP::magicka_frio_maximo },
            { "Consequencias", "fStaminaFrioInicio", nullptr, nullptr, nullptr, &CP::stamina_frio_inicio },
            { "Consequencias", "fStaminaFrioPleno", nullptr, nullptr, nullptr, &CP::stamina_frio_pleno },
            { "Consequencias", "fStaminaFrioMaximo", nullptr, nullptr, nullptr, &CP::stamina_frio_maximo },
            { "Consequencias", "fConjuracaoCalorInicio", nullptr, nullptr, nullptr, &CP::conjuracao_calor_inicio },
            { "Consequencias", "fConjuracaoCalorPleno", nullptr, nullptr, nullptr, &CP::conjuracao_calor_pleno },
            { "Consequencias", "fConjuracaoCalorMaximo", nullptr, nullptr, nullptr, &CP::conjuracao_calor_maximo_segundos },
            { "Consequencias", "fDividaReferencia", nullptr, nullptr, nullptr, &CP::divida_referencia },
            { "Consequencias", "fDividaPisoRecuperacao", nullptr, nullptr, nullptr, &CP::divida_recuperacao_piso },
            { "Consequencias", "fDividaAvisoLeve", nullptr, nullptr, nullptr, &CP::divida_aviso_leve },
            { "Consequencias", "fDividaAvisoPesada", nullptr, nullptr, nullptr, &CP::divida_aviso_pesada },
            { "Consequencias", "fDesmaioIntervalo", nullptr, nullptr, nullptr, &CP::desmaio_intervalo_segundos },
            { "Consequencias", "fVolumeTeto", nullptr, nullptr, nullptr, &CP::volume_teto },
            { "Consequencias", "fLentidaoFrioInicio", nullptr, nullptr, nullptr, &CP::lentidao_frio_inicio },
            { "Consequencias", "fLentidaoFrioPleno", nullptr, nullptr, nullptr, &CP::lentidao_frio_pleno },
            { "Consequencias", "fLentidaoFrioMaximo", nullptr, nullptr, nullptr, &CP::lentidao_frio_maximo },
            { "Consequencias", "fLentidaoCalorInicio", nullptr, nullptr, nullptr, &CP::lentidao_calor_inicio },
            { "Consequencias", "fLentidaoCalorPleno", nullptr, nullptr, nullptr, &CP::lentidao_calor_pleno },
            { "Consequencias", "fLentidaoCalorMaximo", nullptr, nullptr, nullptr, &CP::lentidao_calor_maximo },
            { "Consequencias", "fArcoEscala", nullptr, nullptr, nullptr, &CP::arco_escala },
            { "Consequencias", "fPassoMinimo", nullptr, nullptr, nullptr, &CP::passo_minimo },
            { "Consequencias", "fRefrescoCarga", nullptr, nullptr, nullptr, &CP::refresco_carga },
            { "Consequencias", "fDesmaioEmpurrao", nullptr, nullptr, nullptr, &CP::desmaio_empurrao },
            { "Desmaio", "fAldeiaChance", nullptr, nullptr, nullptr, &CP::resgate_aldeia_chance },
            { "Desmaio", "fAldeiaAlcance", nullptr, nullptr, nullptr, &CP::resgate_aldeia_alcance_m },
            { "Desmaio", "fEstradaChance", nullptr, nullptr, nullptr, &CP::resgate_estrada_chance },
            { "Desmaio", "fEstradaAlcance", nullptr, nullptr, nullptr, &CP::resgate_estrada_alcance_m },
            { "Desmaio", "fSeguidorChance", nullptr, nullptr, nullptr, &CP::resgate_seguidor_chance },
            { "Desmaio", "fSeguidorAlcance", nullptr, nullptr, nullptr, &CP::resgate_seguidor_alcance_m },
            { "Desmaio", "fChanceTeto", nullptr, nullptr, nullptr, &CP::resgate_chance_teto },
            { "Desmaio", "fRouboChance", nullptr, nullptr, nullptr, &CP::resgate_roubo_chance },
            { "Desmaio", "fRouboOuroMin", nullptr, nullptr, nullptr, &CP::resgate_roubo_ouro_min },
            { "Desmaio", "fRouboOuroMax", nullptr, nullptr, nullptr, &CP::resgate_roubo_ouro_max },
            { "Desmaio", "fMorteChance", nullptr, nullptr, nullptr, &CP::resgate_morte_chance },
            { "Desmaio", "fCalorChance", nullptr, nullptr, nullptr, &CP::resgate_calor_chance },
            { "Desmaio", "fCalorAguaAlcance", nullptr, nullptr, nullptr, &CP::resgate_calor_agua_alcance_m },
            { "Desmaio", "fCalorSombraAlcance", nullptr, nullptr, nullptr, &CP::resgate_calor_sombra_alcance_m },
            { "Desmaio", "fCalorSaidaAlcance", nullptr, nullptr, nullptr, &CP::resgate_calor_saida_alcance_m },
            { "Desmaio", "fCalorSeguidorAlcance", nullptr, nullptr, nullptr, &CP::resgate_calor_seguidor_alcance },
            // D210: the rescue that varies.
            { "Desmaio", "fSorteioRaio", nullptr, nullptr, nullptr, &CP::resgate_sorteio_raio_m },
            { "Desmaio", "fSorteioEscala", nullptr, nullptr, nullptr, &CP::resgate_sorteio_escala_m },
            { "Desmaio", "fPesoEstalagem", nullptr, nullptr, nullptr, &CP::resgate_peso_estalagem },
            { "Desmaio", "fPesoTemplo", nullptr, nullptr, nullptr, &CP::resgate_peso_templo }, // D347
            { "Desmaio", "fTelaPreta", nullptr, nullptr, nullptr, &CP::resgate_tela_preta_segundos },
            { "Desmaio", "fQueda", nullptr, nullptr, nullptr, &CP::resgate_queda_segundos },
            { "Desmaio", "fVoltaDoPreto", nullptr, nullptr, nullptr, &CP::resgate_volta_do_preto_segundos },
            // Fase 14 (D256, D257, D260): the stage skills, frostbite, the blackout.
            { "Consequencias", "fRegenVidaComFrio", nullptr, nullptr, nullptr, &CP::regen_vida_comfrio },
            { "Consequencias", "fPericiaCombateCongelando", nullptr, nullptr, nullptr, &CP::pericia_combate_congelando },
            { "Consequencias", "fPericiaCombateHipotermia", nullptr, nullptr, nullptr, &CP::pericia_combate_hipotermia },
            { "Consequencias", "fPericiaCombateMorte", nullptr, nullptr, nullptr, &CP::pericia_combate_morte },
            { "Consequencias", "fPericiaLadinoCongelando", nullptr, nullptr, nullptr, &CP::pericia_ladino_congelando },
            { "Consequencias", "fPericiaLadinoHipotermia", nullptr, nullptr, nullptr, &CP::pericia_ladino_hipotermia },
            { "Consequencias", "fPericiaLadinoMorte", nullptr, nullptr, nullptr, &CP::pericia_ladino_morte },
            { "Consequencias", "fPericiaFurtividadeFalaHipotermia", nullptr, nullptr, nullptr, &CP::pericia_furtividade_fala_hipotermia },
            { "Consequencias", "fPericiaFurtividadeFalaMorte", nullptr, nullptr, nullptr, &CP::pericia_furtividade_fala_morte },
            { "Ulceracao", "fLimiar", nullptr, nullptr, nullptr, &CP::ulceracao_limiar },
            { "Ulceracao", "fIntervalo", nullptr, nullptr, nullptr, &CP::ulceracao_intervalo_segundos },
            { "Ulceracao", "fChance", nullptr, nullptr, nullptr, &CP::ulceracao_chance },
            { "Ulceracao", "fChanceResgate", nullptr, nullptr, nullptr, &CP::ulceracao_chance_resgate },
            { "Ulceracao", "fCuraSegundos", nullptr, nullptr, nullptr, &CP::ulceracao_cura_segundos },
            { "Ulceracao", "fCuraLimiar", nullptr, nullptr, nullptr, &CP::ulceracao_cura_limiar },
            { "Ulceracao", "fCorpoRegen", nullptr, nullptr, nullptr, &CP::ulceracao_corpo_regen },
            { "Ulceracao", "fCabecaFala", nullptr, nullptr, nullptr, &CP::ulceracao_cabeca_fala },
            { "Ulceracao", "fCabecaMagia", nullptr, nullptr, nullptr, &CP::ulceracao_cabeca_magia },
            { "Ulceracao", "fMaosArmas", nullptr, nullptr, nullptr, &CP::ulceracao_maos_armas },
            { "Ulceracao", "fMaosLadino", nullptr, nullptr, nullptr, &CP::ulceracao_maos_ladino },
            { "Ulceracao", "fMaosArco", nullptr, nullptr, nullptr, &CP::ulceracao_maos_arco },
            { "Ulceracao", "fMaosConjuracao", nullptr, nullptr, nullptr, &CP::ulceracao_maos_conjuracao },
            { "Ulceracao", "fPesVelocidade", nullptr, nullptr, nullptr, &CP::ulceracao_pes_velocidade },
            { "Ulceracao", "fPesFurtividade", nullptr, nullptr, nullptr, &CP::ulceracao_pes_furtividade },
            { "Desmaio", "fBlackout", nullptr, nullptr, nullptr, &CP::resgate_blackout_segundos },
            { "Desmaio", "fHorasMin", nullptr, nullptr, nullptr, &CP::resgate_horas_min },
            { "Desmaio", "fHorasMax", nullptr, nullptr, nullptr, &CP::resgate_horas_max },
            { "Desmaio", "fCorpoNoLugarFrio", nullptr, nullptr, nullptr, &CP::resgate_corpo_no_lugar_frio },
            { "Desmaio", "fCorpoNoLugarCalor", nullptr, nullptr, nullptr, &CP::resgate_corpo_no_lugar_calor },
            { "Desmaio", "fCorpoResgatadoFrio", nullptr, nullptr, nullptr, &CP::resgate_corpo_resgatado_frio },
            { "Desmaio", "fCorpoResgatadoCalor", nullptr, nullptr, nullptr, &CP::resgate_corpo_resgatado_calor },
            { "Desmaio", "fUmidadeAgua", nullptr, nullptr, nullptr, &CP::resgate_umidade_agua },
            { "Desmaio", "fIntervaloAposAcordar", nullptr, nullptr, nullptr, &CP::resgate_intervalo_apos_acordar_segundos },
            { "Desmaio", "fIntervaloAposAcordarNaAgua", nullptr, nullptr, nullptr, &CP::resgate_intervalo_apos_acordar_agua_segundos },
            { "Desmaio", "fQuedaAckEspera", nullptr, nullptr, nullptr, &CP::resgate_queda_ack_espera },
            { "Desmaio", "fQuedaSomJoelhos", nullptr, nullptr, nullptr, &CP::resgate_queda_som_joelhos },
            { "Desmaio", "fQuedaVolumeJoelhos", nullptr, nullptr, nullptr, &CP::resgate_queda_volume_joelhos },
            { "Desmaio", "fQuedaSomCorpo", nullptr, nullptr, nullptr, &CP::resgate_queda_som_corpo },
            { "Desmaio", "fQuedaVolumeCorpo", nullptr, nullptr, nullptr, &CP::resgate_queda_volume_corpo },
            { "Desmaio", "fQuedaSomAtraso", nullptr, nullptr, nullptr, &CP::resgate_queda_som_atraso },
            { "Desmaio", "fQuedaEscuro", nullptr, nullptr, nullptr, &CP::resgate_queda_escuro },
            { "Desmaio", "fSecoAlcance", nullptr, nullptr, nullptr, &CP::resgate_seco_alcance_m },
        };

        using VP = Apply::VisualParams;

        struct VisualFloat
        {
            std::string_view key;
            float VP::* field;
            float min = 0.0f;
            float max = std::numeric_limits<float>::infinity();
        };

        constexpr VisualFloat kVisualFloats[] = {
            { "fMensagemIntervaloSeg", &VP::mensagem_intervalo_segundos },
            { "fBeberCanecaSeg", &VP::beber_caneca_segundos }, // D291
            { "fBeberGuardarSeg", &VP::beber_guardar_segundos }, // D311
            { "fBeberIdleSeg", &VP::beber_idle_segundos },       // D311
            { "fTelaForca1", &VP::tela_forca_1 },
            { "fTelaForca2", &VP::tela_forca_2 },
            { "fTelaForca3", &VP::tela_forca_3 },
            { "fTremorForca", &VP::tremor_forca },
            { "fTremorDuracaoSeg", &VP::tremor_duracao_segundos },
            { "fTremorIntervaloSeg", &VP::tremor_intervalo_segundos },
            { "fSomGeloVolume", &VP::som_gelo_volume },
            { "fSinalFrioIntervaloSeg", &VP::sinal_frio_intervalo_segundos },
            { "fSinalFrioDepoisLutaSeg", &VP::sinal_frio_depois_luta_segundos },
            { "fSinalFrioPerigoMetros", &VP::sinal_frio_perigo_metros },
            { "fSinalFrioParadoSeg", &VP::sinal_frio_parado_segundos },
            { "fSinalFrioMaosParadoSeg", &VP::sinal_frio_maos_parado_segundos },
            { "fSinalFrioCarenciaSeg", &VP::sinal_frio_carencia_segundos },
            { "fSinalFrioGestoSeg", &VP::sinal_frio_gesto_segundos },
            { "fSinalCalorIntervaloSeg", &VP::sinal_calor_intervalo_segundos,
                Apply::kHeatGestureIntervalMin, Apply::kHeatGestureIntervalMax },
        };

        struct VisualForm
        {
            std::string_view key;
            Apply::FormRef VP::* field;
        };

        constexpr VisualForm kVisualForms[] = {
            { "sTelaFrio", &VP::tela_frio },
            { "sTelaCalor", &VP::tela_calor },
            { "sDesmaioImod", &VP::desmaio_imod },
            { "sBeberIdle", &VP::beber_idle },
            { "sBeberObjeto", &VP::beber_objeto }, // D291
            { "sSinalFrioIdle", &VP::sinal_frio_idle },
            { "sSinalFrioIdleFogo", &VP::sinal_frio_idle_fogo }, // D306
            { "sSomGelo", &VP::som_gelo },
        };

        // [Visual]: the numbers, the forms as "Plugin.esm|HEX", and one text
        // per stage and trend. The switches are read with the other bools.
        void ApplyVisual(const Ini& ini, Apply::VisualParams& visual, IniApplyResult& result)
        {
            for (const auto& binding : kVisualFloats) {
                if (!ini.Get("Visual", binding.key)) {
                    continue;
                }
                const auto value = ini.GetFloat("Visual", binding.key);
                if (!value || *value < binding.min || *value > binding.max) {
                    ++result.rejected;
                    continue;
                }
                visual.*binding.field = *value;
                ++result.applied;
            }
            for (const auto& binding : kVisualForms) {
                const auto raw = ini.Get("Visual", binding.key);
                if (!raw) {
                    continue;
                }
                if (const auto ref = Apply::ParseFormRef(*raw)) {
                    visual.*binding.field = *ref;
                    ++result.applied;
                } else {
                    ++result.rejected;
                }
            }
            for (std::size_t i = 0; i < Apply::kStageCount; ++i) {
                const auto stage = static_cast<Engine::Thermal::Stage>(i);
                for (const auto trend : { Apply::MessageTrend::Worse, Apply::MessageTrend::Better }) {
                    const auto raw = ini.Get("Visual", Apply::MessageKey(stage, trend));
                    if (!raw) {
                        continue;
                    }
                    if (raw->empty()) {
                        ++result.rejected;
                        continue;
                    }
                    visual.mensagem_texto[i][trend == Apply::MessageTrend::Worse ? 0 : 1] = *raw;
                    ++result.applied;
                }
            }
        }
    }

    Ini Ini::Parse(std::string_view text)
    {
        Ini ini;
        if (text.starts_with("\xEF\xBB\xBF")) {
            text.remove_prefix(3);
        }
        std::string section;
        while (!text.empty()) {
            const auto eol = text.find('\n');
            std::string_view line = text.substr(0, eol);
            text = (eol == std::string_view::npos) ? std::string_view{} : text.substr(eol + 1);

            if (const auto comment = line.find_first_of(";#"); comment != std::string_view::npos) {
                line = line.substr(0, comment);
            }
            line = Trim(line);
            if (line.empty()) {
                continue;
            }
            if (line.front() == '[') {
                if (line.back() != ']' || line.size() < 3) {
                    ++ini._malformed;
                    continue;
                }
                section = std::string(Trim(line.substr(1, line.size() - 2)));
                continue;
            }
            const auto eq = line.find('=');
            if (eq == std::string_view::npos || section.empty()) {
                ++ini._malformed;
                continue;
            }
            const auto key = Trim(line.substr(0, eq));
            const auto value = Trim(line.substr(eq + 1));
            if (key.empty()) {
                ++ini._malformed;
                continue;
            }
            ini._values[Key(section, key)] = std::string(value);
            ini._ordered.push_back({ Lower(section), { std::string(key), std::string(value) } });
        }
        return ini;
    }

    std::optional<std::string> Ini::Get(std::string_view section, std::string_view key) const
    {
        if (const auto it = _values.find(Key(section, key)); it != _values.end()) {
            return it->second;
        }
        return std::nullopt;
    }

    std::optional<float> Ini::GetFloat(std::string_view section, std::string_view key) const
    {
        const auto raw = Get(section, key);
        return raw ? ParseFloat(*raw) : std::nullopt;
    }

    std::optional<bool> Ini::GetBool(std::string_view section, std::string_view key) const
    {
        const auto raw = Get(section, key);
        if (!raw) {
            return std::nullopt;
        }
        const std::string value = Lower(Trim(*raw));
        if (value == "1" || value == "true" || value == "on") {
            return true;
        }
        if (value == "0" || value == "false" || value == "off") {
            return false;
        }
        return std::nullopt;
    }

    std::vector<std::pair<std::string, std::string>> Ini::Section(std::string_view section) const
    {
        std::vector<std::pair<std::string, std::string>> out;
        const std::string wanted = Lower(section);
        for (const auto& [sec, kv] : _ordered) {
            if (sec == wanted) {
                out.push_back(kv);
            }
        }
        return out;
    }

    IniApplyResult ApplyWidgetPlacement(const Ini& ini, Apply::ThermometerParams& thermometer)
    {
        IniApplyResult result;
        const auto apply_bool = [&](std::string_view key, bool& target) {
            if (!ini.Get("Thermometer", key)) {
                return;
            }
            if (const auto value = ini.GetBool("Thermometer", key)) {
                target = *value;
                ++result.applied;
            } else {
                ++result.rejected;
            }
        };
        // Out of range is refused, not clamped (D211).
        const auto apply_range = [&](std::string_view key, float low, float high, float& target) {
            if (!ini.Get("Thermometer", key)) {
                return;
            }
            const auto value = ini.GetFloat("Thermometer", key);
            if (value && *value >= low && *value <= high) {
                target = *value;
                ++result.applied;
            } else {
                ++result.rejected;
            }
        };
        // D211: the thermometer widget.
        apply_bool("bThermometerWidget", thermometer.widget_ligado);
        apply_range("fThermometerWidgetX", 0.0f, 1.0f, thermometer.widget_x);
        apply_range("fThermometerWidgetY", 0.0f, 4000.0f, thermometer.widget_y);
        apply_range("fThermometerWidgetScale", 1.0f, 6.0f, thermometer.widget_escala);
        // D224, D228: the body widget and its own place.
        apply_range("fBodyWidgetX", 0.0f, 1.0f, thermometer.corpo_widget_x);
        apply_range("fBodyWidgetY", 0.0f, 4000.0f, thermometer.corpo_widget_y);
        apply_bool("bBodyWidget", thermometer.corpo_widget_ligado);
        // D344: the two bars.
        apply_range("fBarX", 0.0f, 1.0f, thermometer.barra_x);
        apply_range("fBarY", 0.0f, 4000.0f, thermometer.barra_y);
        apply_bool("bWetBarOwnPlace", thermometer.umidade_lugar);
        apply_range("fWetBarX", 0.0f, 1.0f, thermometer.umidade_x);
        apply_range("fWetBarY", 0.0f, 4000.0f, thermometer.umidade_y);
        if (ini.Get("Thermometer", "iBodyWidgetPlace")) {
            const auto value = ini.GetFloat("Thermometer", "iBodyWidgetPlace");
            if (value && *value >= 0.0f && *value <= 2.0f && *value == static_cast<float>(static_cast<int>(*value))) {
                thermometer.corpo_widget_lugar = static_cast<int>(*value);
                ++result.applied;
            } else {
                ++result.rejected;
            }
        }
        return result;
    }

    IniApplyResult ApplyIni(const Ini& ini, MapperParams& mapper, Engine::Thermal::ThermalParams& thermal,
        Apply::ConsequenceParams& consequences, DebugFlags& debug, Apply::VisualParams& visual)
    {
        IniApplyResult result;

        for (const auto& binding : kFloats) {
            if (!ini.Get(binding.section, binding.key)) {
                continue;
            }
            const auto value = ini.GetFloat(binding.section, binding.key);
            if (!value) {
                ++result.rejected;
                continue;
            }
            if (binding.nested) {
                *binding.nested(mapper) = *value;
            } else if (binding.consequence) {
                consequences.*binding.consequence = *value;
            } else if (binding.mapper) {
                mapper.*binding.mapper = *value;
            } else {
                thermal.*binding.thermal = *value;
            }
            ++result.applied;
        }

        const auto apply_bool = [&](std::string_view section, std::string_view key, bool& target) {
            if (!ini.Get(section, key)) {
                return;
            }
            if (const auto value = ini.GetBool(section, key)) {
                target = *value;
                ++result.applied;
            } else {
                ++result.rejected;
            }
        };
        apply_bool("Debug", "bThermalReadingKey", debug.thermal_reading_key);
        apply_bool("Debug", "bDumpTick", debug.dump_tick);
        apply_bool("Debug", "bReceitasSonda", debug.show_probe_recipes);
        apply_bool("Debug", "bScanNearby", debug.scan_nearby);
        apply_bool("Debug", "bLogCost", debug.log_cost);
        apply_bool("Consequencias", "bCalorLetal", consequences.calor_letal_ligado);
        apply_bool("Consequencias", "bLigado", consequences.ligado);
        apply_bool("Consequencias", "bRefrescarVelocidade", consequences.refrescar_velocidade);
        apply_bool("Consequencias", "bCombateSuspende", consequences.combate_suspende);
        apply_bool("Desmaio", "bResgate", consequences.resgate_ligado);
        apply_bool("Desmaio", "bAntesDaMorte", consequences.resgate_desmaio_antes_da_morte);
        apply_bool("Desmaio", "bCaixaAoAcordar", consequences.resgate_caixa_ao_acordar);
        apply_bool("Desmaio", "bQuedaAnimada", consequences.resgate_queda_animada); // D315
        apply_bool("Desmaio", "bBlackoutPrimeiraPessoa", consequences.resgate_blackout_primeira_pessoa);
        apply_bool("Ulceracao", "bLigado", consequences.ulceracao_ligada);
        apply_bool("NPCs", "bLigado", consequences.npc_ligado);
        apply_bool("Visual", "bMensagem", visual.mensagem_ligada);
        apply_bool("Visual", "bMensagemCor", visual.mensagem_cor);
        apply_bool("Visual", "bTela", visual.tela_ligada);
        apply_bool("Visual", "bTremor", visual.tremor_ligado);
        apply_bool("Visual", "bDesmaioFade", visual.desmaio_fade);
        apply_bool("Visual", "bBeber", visual.beber_ligado);
        apply_bool("Visual", "bBeberCaneca", visual.beber_caneca); // D291
        apply_bool("Visual", "bBarra", visual.barra_ligada);
        apply_bool("Visual", "bEfeitoEstagio", visual.efeito_estagio_ligado);
        apply_bool("Visual", "bSinalFrio", visual.sinal_frio_ligado);
        apply_bool("Visual", "bSinalCalor", visual.sinal_calor_ligado);
        apply_bool("Visual", "bSinalCalorEmMovimento", visual.sinal_calor_movimento_ligado);
        apply_bool("Marcadores", "bMarcadores", visual.marcadores.ligado);
        apply_bool("CSF", "bLigado", mapper.csf_ligado);
        apply_bool("CSF", "bAvisoNivel", mapper.pericia_aviso_nivel); // D297
        apply_bool("Acampamento", "bBlueprint", mapper.blueprint_ligado);
        apply_bool("Acampamento", "bLuzNaTenda", mapper.luz_na_tenda); // D271
        apply_bool("Umidade", "bMolhandoNaoSeca", mapper.molhando_nao_seca); // D264
        apply_bool("Visual", "bSomGelo", visual.som_gelo_ligado);           // D266
        apply_bool("Comida", "bLigado", mapper.comida_ligado);              // D281
        apply_bool("Comida", "bImpulsoLigado", mapper.comida_impulso_ligado);
        apply_bool("Comida", "bCartaoCalor", mapper.comida_cartao);
        apply_bool("Comida", "bNoBasico", mapper.comida_no_basico);         // D282
        apply_bool("Magia", "bVentoSegura", mapper.magia_vento_segura);     // D289
        apply_bool("Abrigo", "bEnceradaSoltaMolhado", mapper.material_encerada.solta_molhado); // D335
        apply_bool("Abrigo", "bForradaSoltaMolhado", mapper.material_forrada.solta_molhado);
        apply_bool("Abrigo", "bSimplesSoltaMolhado", mapper.material_simples.solta_molhado);
        ApplyVisual(ini, visual, result);
        // Whole numbers in a range; anything else is rejected, not rounded.
        const auto apply_int = [&](std::string_view section, std::string_view key, int low, int high, int& target) {
            if (!ini.Get(section, key)) {
                return;
            }
            const auto value = ini.GetFloat(section, key);
            if (value && *value >= static_cast<float>(low) && *value <= static_cast<float>(high)
                && *value == static_cast<float>(static_cast<int>(*value))) {
                target = static_cast<int>(*value);
                ++result.applied;
            } else {
                ++result.rejected;
            }
        };
        apply_int("NPCs", "iTetoAtores", 0, 1000, consequences.npc_teto_atores);
        apply_int("Visual", "iSomGeloNivel", 1, 3, visual.som_gelo_nivel); // D266
        apply_int("Acampamento", "iModeloTenda", 0, 1, mapper.modelo_tenda); // D278
        apply_int("CSF", "iNivelInicial", 0, 99, mapper.pericia_nivel_inicial);    // D296
        apply_int("CSF", "iNivelMaximo", 1, 100, mapper.pericia_nivel_maximo);     // D296
        apply_int("CSF", "iNiveisPorPonto", 1, 100, mapper.pericia_niveis_por_ponto); // D296
        apply_int("NPCs", "iSeguidorBleedout", 0, 2, consequences.seguidor_bleedout);
        apply_int("NPCs", "iSeguidorRefresco", 0, 2, consequences.seguidor_refresco);
        apply_int("Desmaio", "iSorteioQuantos", 1, 20, consequences.resgate_sorteio_quantos);
        apply_int("Ulceracao", "iTeto", 1, 10, consequences.ulceracao_teto);
        // Fase 10G (D154): the blueprint keys, DirectInput codes; 0 = no key.
        apply_int("Acampamento", "iTeclaConfirmar", 0, kShortcutMax, mapper.blueprint_tecla_confirmar);
        apply_int("Acampamento", "iTeclaGirarEsquerda", 0, kShortcutMax, mapper.blueprint_tecla_girar_esquerda);
        apply_int("Acampamento", "iTeclaGirarDireita", 0, kShortcutMax, mapper.blueprint_tecla_girar_direita);
        apply_int("Acampamento", "iTeclaCancelar", 0, kShortcutMax, mapper.blueprint_tecla_cancelar);
        // Fase 12 B: the camp wheel.
        apply_bool("Acampamento", "bRoda", mapper.roda_ligada);
        apply_int("Acampamento", "iTeclaRoda", 0, kShortcutMax, mapper.roda_tecla);
        // [Thermometer] (D142 B, D147): on by default since D251; the interval
        // floor keeps the always-on line from flooding the HUD message queue.
        apply_bool("Thermometer", "bThermometerEnabled", visual.termometro.ligado);
        apply_bool("Thermometer", "bThermometerAlways", visual.termometro.sempre);
        apply_bool("Thermometer", "bThermometerShowSheltered", visual.termometro.mostrar_abrigo);
        apply_int("Thermometer", "iThermometerMode", 0, 2, visual.termometro.modo);
        // D211, D224, D228: the widgets (D235: shared with the live push).
        {
            const IniApplyResult placement = ApplyWidgetPlacement(ini, visual.termometro);
            result.applied += placement.applied;
            result.rejected += placement.rejected;
        }
        // Fase 13 (D251-D254): the reading and the causes. A number out of
        // its range is refused, not clamped; an empty text is refused.
        {
            const auto apply_range = [&](std::string_view section, std::string_view key, float low, float high,
                                         float& target) {
                if (!ini.Get(section, key)) {
                    return;
                }
                const auto value = ini.GetFloat(section, key);
                if (value && *value >= low && *value <= high) {
                    target = *value;
                    ++result.applied;
                } else {
                    ++result.rejected;
                }
            };
            const auto apply_text = [&](std::string_view section, std::string_view key, std::string& target) {
                const auto raw = ini.Get(section, key);
                if (!raw) {
                    return;
                }
                if (raw->empty()) {
                    ++result.rejected;
                    return;
                }
                target = std::string(*raw);
                ++result.applied;
            };
            auto& reading = visual.leitura;
            apply_int("Leitura", "iTecla", 0, kShortcutMax, reading.tecla);
            apply_int("Leitura", "iForma", 0, 1, reading.forma);
            apply_range("Leitura", "fTendenciaSeg", 3.0f, 600.0f, reading.tendencia_segundos);
            apply_range("Leitura", "fTendenciaPasso", 0.1f, 50.0f, reading.tendencia_passo);
            apply_range("Leitura", "fAqueceLeve", 0.0f, 200.0f, reading.aquece_leve);
            apply_range("Leitura", "fAqueceMedio", 0.0f, 200.0f, reading.aquece_medio);
            apply_range("Leitura", "fAqueceMuito", 0.0f, 200.0f, reading.aquece_muito);
            apply_range("Leitura", "fVedaPouco", 0.0f, 1.0f, reading.veda_pouco);
            apply_range("Leitura", "fVedaMetade", 0.0f, 1.0f, reading.veda_metade);
            apply_range("Leitura", "fVedaMuito", 0.0f, 1.0f, reading.veda_muito);
            auto& causes = visual.causas;
            apply_bool("Causas", "bVento", causes.vento);
            apply_bool("Causas", "bSuor", causes.suor);
            apply_bool("Causas", "bMolhado", causes.molhado);
            apply_range("Causas", "fIntervaloSeg", 0.0f, 3600.0f, causes.intervalo_segundos);
            apply_range("Causas", "fVentoForte", 0.0f, 200.0f, causes.vento_forte);
            apply_range("Causas", "fVedacaoBaixa", 0.0f, 1.0f, causes.vedacao_baixa);
            apply_range("Causas", "fSuorExtra", 0.0f, 100.0f, causes.suor_extra);
            apply_text("Causas", "sVento", causes.texto_vento);
            apply_text("Causas", "sSuor", causes.texto_suor);
            apply_text("Causas", "sMolhado", causes.texto_molhado);
            // Fase 18 (D317-D323): the first run. A text writes a line break
            // as a backslash and an n (an .ini value is one line).
            auto& intro = visual.inicio;
            apply_bool("Inicio", "bLigado", intro.ligado);
            apply_bool("Inicio", "bBoasVindas", intro.boas_vindas);
            apply_bool("Inicio", "bLivro", intro.livro);
            apply_bool("Inicio", "bAvisos", intro.avisos);
            apply_bool("Inicio", "bAvisoKit", intro.aviso_kit);
            int forma = static_cast<int>(intro.forma);
            apply_int("Inicio", "iForma", 0, 1, forma);
            intro.forma = static_cast<Apply::IntroForm>(forma);
            apply_range("Inicio", "fEsperaAposCargaSeg", 0.0f, 600.0f, intro.espera_apos_carga_segundos);
            apply_range("Inicio", "fIntervaloSeg", 0.0f, 3600.0f, intro.intervalo_segundos);
            // D341: the warning when the cold starts to wound (not first run).
            apply_bool("Inicio", "bAvisoDano", intro.aviso_dano);
            apply_range("Inicio", "fAvisoDanoIntervaloSeg", 0.0f, 3600.0f, intro.aviso_dano_intervalo_segundos);
            apply_text("Inicio", "sAvisoDano", intro.texto_dano);
            for (std::size_t i = 0; i < Apply::kIntroEventCount; ++i) {
                const auto event = static_cast<Apply::IntroEvent>(i);
                const std::string suffix(Apply::IntroIniSuffix(event));
                if (Apply::IsIntroHint(event)) {
                    bool on = intro.aviso[i];
                    apply_bool("Inicio", "bAviso" + suffix, on);
                    intro.aviso[i] = on;
                }
                const std::string key = Apply::IsIntroHint(event) ? "sAviso" + suffix : "s" + suffix;
                std::string text = intro.texto[i];
                apply_text("Inicio", key, text);
                std::string unescaped;
                for (std::size_t c = 0; c < text.size(); ++c) {
                    if (text[c] == '\\' && c + 1 < text.size() && text[c + 1] == 'n') {
                        unescaped += '\n';
                        ++c;
                    } else {
                        unescaped += text[c];
                    }
                }
                intro.texto[i] = unescaped;
            }
        }
        // D220: the marker effects. Out of range is refused, not clamped.
        const auto apply_marker = [&](std::string_view key, float low, float high, float& target) {
            if (!ini.Get("Marcadores", key)) {
                return;
            }
            const auto value = ini.GetFloat("Marcadores", key);
            if (value && *value >= low && *value <= high) {
                target = *value;
                ++result.applied;
            } else {
                ++result.rejected;
            }
        };
        apply_marker("fFrioTermometro", -200.0f, 200.0f, visual.marcadores.frio_termometro);
        apply_marker("fCalorTermometro", -200.0f, 200.0f, visual.marcadores.calor_termometro);
        apply_marker("fHistereseTermometro", 0.0f, 50.0f, visual.marcadores.histerese_termometro);
        apply_marker("fHistereseCorpo", 0.0f, 50.0f, visual.marcadores.histerese_corpo);
        apply_marker("fEncharcado", 0.0f, 1.0f, visual.marcadores.encharcado);
        apply_marker("fHistereseUmidade", 0.0f, 0.5f, visual.marcadores.histerese_umidade);
        if (ini.Get("Thermometer", "fThermometerUpdateSec")) {
            const auto value = ini.GetFloat("Thermometer", "fThermometerUpdateSec");
            if (value && *value >= 1.0f && *value <= 600.0f) {
                visual.termometro.intervalo = *value;
                ++result.applied;
            } else {
                ++result.rejected;
            }
        }
        if (ini.Get("Debug", "iCustoACadaTiques")) {
            const auto value = ini.GetFloat("Debug", "iCustoACadaTiques");
            if (value && *value >= 1.0f) {
                debug.cost_every_ticks = static_cast<int>(*value);
                ++result.applied;
            } else {
                ++result.rejected;
            }
        }

        // So do harness (D021). Fora do modelo do .ini de proposito: o
        // jogador nao tem o que fazer com elas.
        if (const auto value = ini.Get("Debug", "sMarca")) {
            debug.marca = *value;
            ++result.applied;
        }
        if (const auto value = ini.Get("Debug", "sAcampamento")) {
            debug.acampamento = *value;
            ++result.applied;
        }
        if (const auto value = ini.Get("Debug", "sDesmaio")) {
            debug.desmaio = *value;
            ++result.applied;
        }
        apply_bool("Debug", "bDesmaioJogadorSoFade", debug.player_faint_fade_only);
        // D185: the places closed to a rescue. Empty is a valid list (none);
        // a list with an unreadable entry is refused whole.
        // D210: the interiors a rescue may take you into - location keywords,
        // any text (an empty list leaves only the settlement's marker).
        if (const auto value = ini.Get("Desmaio", "sInterioresResgate")) {
            consequences.resgate_interiores = *value;
            ++result.applied;
        }
        if (const auto value = ini.Get("Desmaio", "sInterioresFora")) {
            consequences.resgate_interiores_fora = *value;
            ++result.applied;
        }
        if (const auto value = ini.Get("Desmaio", "sLugaresFechados")) {
            if (Apply::ParseClosedPlaces(*value).rejected == 0) {
                consequences.resgate_lugares_fechados = *value;
                ++result.applied;
            } else {
                ++result.rejected;
            }
        }
        // Fase 15 (D281): what counts as hot food and drink. Empty is a valid
        // list (none); a list with an unreadable entry is refused whole.
        if (const auto value = ini.Get("Comida", "sComidas")) {
            if (ParseHotList(*value).rejected == 0) {
                mapper.comida_lista = *value;
                ++result.applied;
            } else {
                ++result.rejected;
            }
        }
        if (const auto value = ini.Get("Comida", "sBebidas")) {
            if (ParseHotList(*value).rejected == 0) {
                mapper.bebida_lista = *value;
                ++result.applied;
            } else {
                ++result.rejected;
            }
        }
        if (const auto value = ini.Get("Comida", "sBebidasAlcoolicas")) {
            if (ParseHotList(*value).rejected == 0) {
                mapper.alcool_lista = *value;
                ++result.applied;
            } else {
                ++result.rejected;
            }
        }
        if (const auto value = ini.Get("Comida", "sRefrescantes")) {
            if (ParseHotList(*value).rejected == 0) {
                mapper.comida_refrescante_lista = *value;
                ++result.applied;
            } else {
                ++result.rejected;
            }
        }
        // D171: the player's difficulty, [Geral] iDificuldade, first; the
        // harness's [Debug] iNivel (D021), when the file has it, comes after
        // and wins - a test run keeps its level whatever the menu says.
        apply_int("Geral", "iDificuldade", 0, 2, mapper.nivel);
        apply_int("Consequencias", "iDesfechoFrio", 0, 2, consequences.desfecho_frio_maximo);
        if (ini.Get("Debug", "iNivel")) {
            const auto value = ini.GetFloat("Debug", "iNivel");
            if (value && *value >= 0.0f && *value <= 2.0f && *value == static_cast<float>(static_cast<int>(*value))) {
                mapper.nivel = static_cast<int>(*value);
                ++result.applied;
            } else {
                ++result.rejected;
            }
        }

        // [Material] Nome = isolamento, vedacao, volume
        ClearMaterialOverrides();
        for (const auto& [name, raw] : ini.Section("Material")) {
            float parts[3]{};
            int count = 0;
            std::string_view rest = raw;
            bool ok = true;
            while (count < 3) {
                const auto comma = rest.find(',');
                const auto piece = rest.substr(0, comma);
                const auto value = ParseFloat(piece);
                if (!value) {
                    ok = false;
                    break;
                }
                parts[count++] = *value;
                if (comma == std::string_view::npos) {
                    break;
                }
                rest = rest.substr(comma + 1);
            }
            if (!ok || count != 3) {
                ++result.rejected;
                continue;
            }
            SetMaterialOverride(name, { parts[0], std::clamp(parts[1], 0.0f, 1.0f), parts[2] });
            ++result.applied;
        }

        return result;
    }
}
