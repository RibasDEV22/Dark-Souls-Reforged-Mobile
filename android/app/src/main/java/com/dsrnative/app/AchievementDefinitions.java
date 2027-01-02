package com.dsrnative.app;

/** Reforged's authored labels for the original 41 achievement IDs.
 * These are presentation defaults, not evidence that an award fired.
 */
final class AchievementDefinitions {
    static final int COUNT = 41;
    private static final String[][] LABELS = {
        {"A Alma Sombria", "Conquiste todos os feitos de Lordran e complete a jornada da Alma Sombria."}, // #0
        {"O Fogo Permanece", "Acenda a Primeira Chama e prolongue a Era do Fogo."}, // #1
        {"Senhor das Trevas", "Afaste-se da Primeira Chama e inaugure a Era da Escuridão."}, // #2
        {"Honra dos Cavaleiros", "Reúna todas as armas raras espalhadas por Lordran."}, // #3
        {"Sabedoria do Sábio", "Aprenda todas as feitiçarias."}, // #4
        {"Pacto das Chamas", "Aprenda todas as piromancias."}, // #5
        {"Preces da Donzela", "Aprenda todos os milagres."}, // #6
        {"O Caminho Branco", "Descubra o pacto do Caminho Branco."}, // #7
        {"Guarda da Princesa", "Descubra o pacto da Guarda da Princesa."}, // #8
        {"Lâmina da Lua Negra", "Descubra o pacto das Lâminas da Lua Negra."}, // #9
        {"Herança da Luz Solar", "Descubra o pacto dos Guerreiros da Luz Solar."}, // #10
        {"Caçador da Floresta", "Descubra o pacto dos Caçadores da Floresta."}, // #11
        {"Espectro Negro", "Descubra o pacto dos Espectros Negros."}, // #12
        {"Caminho do Dragão", "Descubra o pacto do Caminho do Dragão."}, // #13
        {"Servo do Senhor das Tumbas", "Descubra o pacto dos Servos de Nito."}, // #14
        {"Servo do Caos", "Descubra o pacto dos Servos do Caos."}, // #15
        {"Aço Absoluto", "Aprimore uma arma comum até o nível +15."}, // #16
        {"Cristal Perfeito", "Aprimore uma arma de cristal até o nível +5."}, // #17
        {"Fúria do Relâmpago", "Aprimore uma arma de relâmpago até o nível +5."}, // #18
        {"Força Bruta", "Aprimore uma arma bruta até o nível +5."}, // #19
        {"Aço Arcano", "Aprimore uma arma mágica até o nível +10."}, // #20
        {"Encantamento Supremo", "Aprimore uma arma encantada até o nível +5."}, // #21
        {"Fé Forjada", "Aprimore uma arma divina até o nível +10."}, // #22
        {"Poder Oculto", "Aprimore uma arma oculta até o nível +5."}, // #23
        {"Forjada em Fogo", "Aprimore uma arma de fogo até o nível +10."}, // #24
        {"Marca do Caos", "Aprimore uma arma do caos até o nível +5."}, // #25
        {"A Chama Desperta", "Acenda uma fogueira em Lordran."}, // #26
        {"Um Gole de Esperança", "Obtenha o Frasco de Estus."}, // #27
        {"Primeiros Passos em Lordran", "Chegue a Lordran."}, // #28
        {"O Primeiro Sino", "Toque o Sino do Despertar na Igreja dos Mortos-Vivos."}, // #29
        {"O Segundo Sino", "Toque o Sino do Despertar nos Domínios de Quelaag."}, // #30
        {"Rito da Ignição", "Obtenha o Rito da Ignição."}, // #31
        {"Passos no Abismo", "Obtenha a habilidade necessária para atravessar o Abismo."}, // #32
        {"Cidade dos Deuses", "Chegue a Anor Londo."}, // #33
        {"Vaso dos Lordes", "Obtenha o Vaso dos Lordes."}, // #34
        {"O Fim do Senhor das Tumbas", "Derrote Nito, o Senhor das Tumbas."}, // #35
        {"O Caos Desfeito", "Derrote o Leito do Caos."}, // #36
        {"A Queda dos Quatro Reis", "Derrote os Quatro Reis no Abismo."}, // #37
        {"O Dragão Sem Escamas", "Derrote Seath, o Descamado."}, // #38
        {"O Deus da Lua Negra", "Derrote Gwyndolin, o Sol Negro."}, // #39
        {"Silêncio no Mundo Pintado", "Derrote Priscilla no Mundo Pintado."} // #40
    };

    static String name(int id) {
        return id >= 0 && id < COUNT ? LABELS[id][0] : null;
    }

    static String description(int id) {
        return id >= 0 && id < COUNT ? LABELS[id][1] : null;
    }

    private AchievementDefinitions() {}
}
