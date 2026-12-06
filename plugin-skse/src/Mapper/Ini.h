#pragma once

// Ini.h
// Longwinter - Mapper (Fase 2)
//
// Leitor de .ini puro: texto entra, valores saem. Sem arquivo, sem Windows -
// quem le o arquivo do disco e o leitor; aqui so se interpreta, e por isso
// roda no banco.
//
// Formato: [Secao], chave = valor, comentario com ; ou #. Chaves e secoes
// sem distincao de caixa. Linha malformada e ignorada e contada.

#include "Apply/ConsequenceParams.h"
#include "Apply/Visual.h"
#include "Engine/Thermal/ThermalParams.h"
#include "Mapper/MapperParams.h"

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Longwinter::Mapper
{
    struct DebugFlags
    {
        bool show_probe_recipes = false;
        bool thermal_reading_key = false; // N, only on explicit opt-in
        bool dump_tick = false;       // uma linha por tique com TODO campo de entrada e saida
        bool player_faint_fade_only = false; // comparison for the player's fall, not the follower
        bool scan_nearby = false;     // lista o que ha no raio a cada troca de celula (T010)
        bool log_cost = true;         // tempo do tique e numberHighActors, a cada N tiques
        int cost_every_ticks = 20;    // ~1 min com o tique de 3 s

        // So do harness (D021): texto livre que o runner escreve no .ini
        // implantado e a DLL devolve no log, numa linha MARCA. E como uma
        // rodada prova que o log e dela, e como marca a troca de passo.
        // Sem ';' nem '#': os dois abrem comentario e cortam a marca.
        std::string marca;

        // So do harness (Etapa B, D038/D043): "montar/N", "levantar/N" ou
        // "kit/N/<EditorID>". A DLL executa quando o texto MUDA - o sufixo e
        // o que torna duas ordens iguais seguidas duas ordens. Montar e
        // levantar sao o mesmo caminho dos dois poderes. O separador e '/'
        // pelo mesmo motivo da sMarca: ';' e '#' abrem comentario.
        std::string acampamento;

        // So do harness (D158): "<desfecho>/N" impoe o desfecho do desmaio
        // (aldeia, seguidor, roubado, lugar, morte, sombra, agua, saida),
        // com a leitura real do mundo; "frio/N" e "calor/N" sorteiam. Executa
        // quando o texto MUDA. Morte imposta so loga.
        std::string desmaio;
    };

    class Ini
    {
    public:
        static Ini Parse(std::string_view text);

        std::optional<std::string> Get(std::string_view section, std::string_view key) const;
        std::optional<float> GetFloat(std::string_view section, std::string_view key) const;
        std::optional<bool> GetBool(std::string_view section, std::string_view key) const;

        // As chaves de uma secao, na ordem do arquivo.
        std::vector<std::pair<std::string, std::string>> Section(std::string_view section) const;

        int MalformedLines() const { return _malformed; }

    private:
        std::map<std::string, std::string, std::less<>> _values; // "secao.chave" em minusculas
        std::vector<std::pair<std::string, std::pair<std::string, std::string>>> _ordered;
        int _malformed = 0;
    };

    // Aplica o .ini sobre os padroes. Chave ausente = padrao; valor que nao
    // e numero = padrao, e conta em `rejected`. [Material] Nome = i, v, vol
    // sobrescreve um material da tabela. Devolve quantos valores foram lidos.
    struct IniApplyResult
    {
        int applied = 0;
        int rejected = 0;
    };

    IniApplyResult ApplyIni(const Ini& ini, MapperParams& mapper, Engine::Thermal::ThermalParams& thermal,
        Apply::ConsequenceParams& consequences, DebugFlags& debug, Apply::VisualParams& visual);

    // D235: the widgets' switches and places alone - the [Thermometer] keys a
    // menu moves - read exactly as ApplyIni reads them, so a settings write
    // can hand them to the HUD without the whole reload.
    IniApplyResult ApplyWidgetPlacement(const Ini& ini, Apply::ThermometerParams& thermometer);
}
