#include "Mapper/Ini.h"

#include "Mapper/Clothing.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>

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
            { "Celula", "fInteriorPadrao", &MP::interior_padrao },
            { "Celula", "fLuzAmplitude", &MP::luz_amplitude },
            { "Celula", "fExteriorAmeno", &MP::exterior_ameno },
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
            { "Celula", "fCostaFator", &MP::costa_fator },
            { "Celula", "fCostaLimiar", &MP::costa_limiar },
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
            { "Umidade", "fNivelUmido", &MP::nivel_umido },
            { "Umidade", "fNivelMolhado", &MP::nivel_molhado },
            { "Umidade", "fNivelEncharcado", &MP::nivel_encharcado },
            { "Umidade", "fNivelHisterese", &MP::nivel_histerese },
            { "Atividade", "fAndar", &MP::atividade_andar },
            { "Atividade", "fCorrer", &MP::atividade_correr },
            { "Atividade", "fDisparar", &MP::atividade_disparar },
            { "Atividade", "fCombate", &MP::atividade_combate },
            { "Atividade", "fNadar", &MP::atividade_nadar },
            { "Calor", "fGrande", &MP::calor_grande },
            { "Calor", "fMedio", &MP::calor_medio },
            { "Calor", "fPequeno", &MP::calor_pequeno },
            { "Calor", "fOutro", &MP::calor_outro },
            { "Calor", "fRaioBuscaMetros", &MP::raio_busca_metros },
            { "Abrigo", "fBasicaPiso", nullptr, nullptr, [](MP& p) { return &p.abrigo_basica.piso; } },
            { "Abrigo", "fBasicaRaioMetros", nullptr, nullptr, [](MP& p) { return &p.abrigo_basica.raio_metros; } },
            { "Abrigo", "fAvancadaPiso", nullptr, nullptr, [](MP& p) { return &p.abrigo_avancada.piso; } },
            { "Abrigo", "fAvancadaRaioMetros", nullptr, nullptr, [](MP& p) { return &p.abrigo_avancada.raio_metros; } },
            { "Abrigo", "fEspecialPiso", nullptr, nullptr, [](MP& p) { return &p.abrigo_especial.piso; } },
            { "Abrigo", "fEspecialRaioMetros", nullptr, nullptr, [](MP& p) { return &p.abrigo_especial.raio_metros; } },
            { "Abrigo", "fEnceradaDeslocaPiso", nullptr, nullptr, [](MP& p) { return &p.material_encerada.piso_desloca; } },
            { "Abrigo", "fEnceradaBarraChuva", nullptr, nullptr, [](MP& p) { return &p.material_encerada.barra_chuva; } },
            { "Abrigo", "fEnceradaSecar", nullptr, nullptr, [](MP& p) { return &p.material_encerada.secar; } },
            { "Abrigo", "fEnceradaRetemSol", nullptr, nullptr, [](MP& p) { return &p.material_encerada.retem_sol; } },
            { "Abrigo", "fForradaDeslocaPiso", nullptr, nullptr, [](MP& p) { return &p.material_forrada.piso_desloca; } },
            { "Abrigo", "fForradaBarraChuva", nullptr, nullptr, [](MP& p) { return &p.material_forrada.barra_chuva; } },
            { "Abrigo", "fForradaSecar", nullptr, nullptr, [](MP& p) { return &p.material_forrada.secar; } },
            { "Abrigo", "fForradaRetemSol", nullptr, nullptr, [](MP& p) { return &p.material_forrada.retem_sol; } },
            { "Abrigo", "fSolBasico", &MP::sol_basico },
            { "Abrigo", "fSolIntermediario", &MP::sol_intermediario },
            { "Abrigo", "fSolRealista", &MP::sol_realista },
            { "Acampamento", "fGrupoRaioMetros", &MP::grupo_raio_metros },
            { "Acampamento", "fLenhaFogueira", &MP::fogueira_lenha },
            { "Acampamento", "fRaioMetros", &MP::acampamento_raio_metros },
            { "Acampamento", "fFogueiraFolgaMetros", &MP::acampamento_fogueira_folga_metros },
            { "Acampamento", "fEstacaoFolgaMetros", &MP::acampamento_estacao_folga_metros },
            { "Acampamento", "fEstacaoPassoMetros", &MP::acampamento_estacao_passo_metros },
            { "Acampamento", "fSemTendaMetros", &MP::acampamento_sem_tenda_metros },
            { "Acampamento", "fBlueprintDistanciaMetros", &MP::blueprint_distancia_metros },
            { "Acampamento", "fBlueprintDistanciaMaximaMetros", &MP::blueprint_distancia_maxima_metros },
            { "Acampamento", "fPegadaFogueiraMetros", &MP::blueprint_pegada_fogueira_metros },
            { "Acampamento", "fPegadaEstacaoMetros", &MP::blueprint_pegada_estacao_metros },
            { "Acampamento", "fInclinacaoMaximaGraus", &MP::blueprint_inclinacao_maxima_graus },
            { "Acampamento", "fObstaculoMetros", &MP::blueprint_obstaculo_metros },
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
            { "Magia", "fAlivioNovato", nullptr, nullptr, [](MP& p) { return &p.magia_alivio.novato; } },
            { "Magia", "fAlivioAprendiz", nullptr, nullptr, [](MP& p) { return &p.magia_alivio.aprendiz; } },
            { "Magia", "fAlivioAdepto", nullptr, nullptr, [](MP& p) { return &p.magia_alivio.adepto; } },
            { "Magia", "fAlivioRebote", &MP::magia_alivio_rebote },
            { "Magia", "fBebida", &MP::magia_bebida },
            { "Magia", "fAbrigoMenorHoras", &MP::magia_abrigo_menor_horas },
            { "Magia", "fAbrigoMaiorHoras", &MP::magia_abrigo_maior_horas },
            { "Magia", "fConfortoMaior", &MP::magia_conforto_maior },
            // Fase 8: CSF perks - ligado e valores por perk.
            { "CSF", "fPerkTenacidade", &MP::perk_survival_tenacity },
            { "CSF", "fPerkVedacaoSurv", &MP::perk_survival_sealing },
            { "CSF", "fPerkGoleAquecido", &MP::perk_survival_warm_sip },
            { "CSF", "fPerkFogueira", &MP::perk_camping_hearth },
            { "CSF", "fPerkDescanso", &MP::perk_camping_rest },
            { "CSF", "fPerkAbrigo", &MP::perk_camping_conjure },
            { "Tique", "fSegundos", &MP::tique_segundos },
            { "Tique", "fDeltaMaximo", &MP::tique_delta_maximo },
            { "Modelo", "fTaxaEsfriar", nullptr, &TP::taxa_esfriar },
            { "Modelo", "fTaxaAquecer", nullptr, &TP::taxa_aquecer },
            { "Modelo", "fTaxaCalor", nullptr, &TP::taxa_calor },
            { "Modelo", "fAgravoMolhado", nullptr, &TP::agravo_molhado },
            { "Modelo", "fPerdaPorMolhado", nullptr, &TP::perda_por_molhado },
            { "Modelo", "fVolumeLimiar", nullptr, &TP::volume_limiar },
            { "Modelo", "fVolumeFator", nullptr, &TP::volume_fator },
            { "Modelo", "fDividaAcumulo", nullptr, &TP::divida_acumulo_por_grau_segundo },
            { "Modelo", "fDividaDecaimento", nullptr, &TP::divida_decaimento_por_segundo },
            { "Modelo", "fCalorQuedaPorDistancia", nullptr, &TP::calor_queda_por_distancia },
            { "Modelo", "fCalorRetidoMaximo", nullptr, &TP::calor_retido_maximo },
            { "Modelo", "fCalorRetidoMeia", nullptr, &TP::calor_retido_meia },
            { "Modelo", "fDescansoBonusAquecer", nullptr, &TP::descanso_bonus_aquecer },
            { "Modelo", "fDescansoReducaoDivida", nullptr, &TP::descanso_reducao_divida },
            { "Modelo", "fIsolamentoTeto", nullptr, &TP::isolamento_teto },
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
            { "Consequencias", "fLentidaoCongelando", nullptr, nullptr, nullptr, &CP::lentidao_congelando },
            { "Consequencias", "fLentidaoHipotermia", nullptr, nullptr, nullptr, &CP::lentidao_hipotermia },
            { "Consequencias", "fLentidaoSuperaquecido", nullptr, nullptr, nullptr, &CP::lentidao_superaquecido },
            { "Consequencias", "fLentidaoExaustao", nullptr, nullptr, nullptr, &CP::lentidao_exaustao },
            { "Consequencias", "fLentidaoMorte", nullptr, nullptr, nullptr, &CP::lentidao_morte },
            { "Consequencias", "fLentidaoDesmaio", nullptr, nullptr, nullptr, &CP::lentidao_desmaio },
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
            { "Desmaio", "fTelaPreta", nullptr, nullptr, nullptr, &CP::resgate_tela_preta_segundos },
            { "Desmaio", "fQueda", nullptr, nullptr, nullptr, &CP::resgate_queda_segundos },
            { "Desmaio", "fVoltaDoPreto", nullptr, nullptr, nullptr, &CP::resgate_volta_do_preto_segundos },
            { "Desmaio", "fHorasMin", nullptr, nullptr, nullptr, &CP::resgate_horas_min },
            { "Desmaio", "fHorasMax", nullptr, nullptr, nullptr, &CP::resgate_horas_max },
            { "Desmaio", "fCorpoNoLugarFrio", nullptr, nullptr, nullptr, &CP::resgate_corpo_no_lugar_frio },
            { "Desmaio", "fCorpoNoLugarCalor", nullptr, nullptr, nullptr, &CP::resgate_corpo_no_lugar_calor },
            { "Desmaio", "fCorpoResgatadoFrio", nullptr, nullptr, nullptr, &CP::resgate_corpo_resgatado_frio },
            { "Desmaio", "fCorpoResgatadoCalor", nullptr, nullptr, nullptr, &CP::resgate_corpo_resgatado_calor },
            { "Desmaio", "fUmidadeAgua", nullptr, nullptr, nullptr, &CP::resgate_umidade_agua },
            { "Desmaio", "fIntervaloAposAcordar", nullptr, nullptr, nullptr, &CP::resgate_intervalo_apos_acordar_segundos },
        };

        using VP = Apply::VisualParams;

        struct VisualFloat
        {
            std::string_view key;
            float VP::* field;
        };

        constexpr VisualFloat kVisualFloats[] = {
            { "fMensagemIntervaloSeg", &VP::mensagem_intervalo_segundos },
            { "fTelaForca1", &VP::tela_forca_1 },
            { "fTelaForca2", &VP::tela_forca_2 },
            { "fTelaForca3", &VP::tela_forca_3 },
            { "fTremorForca", &VP::tremor_forca },
            { "fTremorDuracaoSeg", &VP::tremor_duracao_segundos },
            { "fTremorIntervaloSeg", &VP::tremor_intervalo_segundos },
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
                if (!value || *value < 0.0f) {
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
        apply_bool("Debug", "bDumpTick", debug.dump_tick);
        apply_bool("Debug", "bScanNearby", debug.scan_nearby);
        apply_bool("Debug", "bLogCost", debug.log_cost);
        apply_bool("Consequencias", "bCalorLetal", consequences.calor_letal_ligado);
        apply_bool("Consequencias", "bLigado", consequences.ligado);
        apply_bool("Consequencias", "bRefrescarVelocidade", consequences.refrescar_velocidade);
        apply_bool("Desmaio", "bResgate", consequences.resgate_ligado);
        apply_bool("Desmaio", "bAntesDaMorte", consequences.resgate_desmaio_antes_da_morte);
        apply_bool("Desmaio", "bCaixaAoAcordar", consequences.resgate_caixa_ao_acordar);
        apply_bool("NPCs", "bLigado", consequences.npc_ligado);
        apply_bool("Visual", "bMensagem", visual.mensagem_ligada);
        apply_bool("Visual", "bMensagemCor", visual.mensagem_cor);
        apply_bool("Visual", "bTela", visual.tela_ligada);
        apply_bool("Visual", "bTremor", visual.tremor_ligado);
        apply_bool("Visual", "bDesmaioFade", visual.desmaio_fade);
        apply_bool("Visual", "bBeber", visual.beber_ligado);
        apply_bool("Visual", "bBarra", visual.barra_ligada);
        apply_bool("Visual", "bEfeitoEstagio", visual.efeito_estagio_ligado);
        apply_bool("CSF", "bLigado", mapper.csf_ligado);
        apply_bool("Acampamento", "bBlueprint", mapper.blueprint_ligado);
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
        apply_int("NPCs", "iSeguidorBleedout", 0, 2, consequences.seguidor_bleedout);
        apply_int("NPCs", "iSeguidorRefresco", 0, 2, consequences.seguidor_refresco);
        // Fase 10G (D154): the blueprint keys, DirectInput codes; 0 = no key.
        apply_int("Acampamento", "iTeclaConfirmar", 0, 255, mapper.blueprint_tecla_confirmar);
        apply_int("Acampamento", "iTeclaGirarEsquerda", 0, 255, mapper.blueprint_tecla_girar_esquerda);
        apply_int("Acampamento", "iTeclaGirarDireita", 0, 255, mapper.blueprint_tecla_girar_direita);
        apply_int("Acampamento", "iTeclaCancelar", 0, 255, mapper.blueprint_tecla_cancelar);
        // [Thermometer] (D142 B, D147): off by default; the interval floor
        // keeps the always-on line from flooding the HUD message queue.
        apply_bool("Thermometer", "bThermometerEnabled", visual.termometro.ligado);
        apply_bool("Thermometer", "bThermometerAlways", visual.termometro.sempre);
        apply_bool("Thermometer", "bThermometerShowSheltered", visual.termometro.mostrar_abrigo);
        apply_int("Thermometer", "iThermometerMode", 0, 2, visual.termometro.modo);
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
