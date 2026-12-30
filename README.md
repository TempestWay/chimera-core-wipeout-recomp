# wipeout-recomp para Chimera

Não ofereço suporte nem me responsabilizo pelo uso do código.

**Runtime experimental para a versão europeia 01.07. Ainda sem menu ou corrida.** O executável original já inicia no miniBox. A tela do core informa a função em que a execução parou. Os quadros dessa tela, inclusive os usados pelo teste de estado, são diagnósticos.

## Uso no Windows x86-64

1. Baixe o artefato `wipeout-recomp-x86_64` do GitHub Actions e extraia `wipeout-recomp.chimeraCore` em `cores` do Chimera 414da0c9 de 12/12.
2. Em New Project, selecione Game e WipEout Omega Collection (runtime test). Use o ZIP64 da sua cópia em Game ZIP. O carregamento pode demorar vários minutos porque o Chimera confere toda a mídia.
3. A alterna entre o ponto de parada e os dados da imagem ligada. O controle do jogo ainda está incompleto.

O identificador interno é CUSA05670, embora o ZIP testado se chame CUSA07671.zip. São aceitos arquivos na raiz ou em CUSA07671/. A execução usa eboot.bin, sce_sys/param.sfo, sce_module/libc.prx, sce_module/libSceFios2.prx, sce_module/libSceNpToolkit2.prx e os nove dataNN.psarc originais. O ZIP de teste contendo só os cinco primeiros arquivos permite conferir a ligação e não entra no executável.

O pacote não contém o jogo, imagens de memória ou saves. Todo o runtime roda no guest do Chimera. Não há LIVE, processo externo, captura de janela ou dependência da instalação do port. Não é necessário fornecer boot.bin ou boot-linked.bin. Os dados em /app0 são somente leitura. Os serviços de usuário simulam um perfil local offline. Não há persistência de progresso.

## Validação

`./test.ps1 -Zip "caminho do ZIP" -Core "caminho do pacote"` cria um projeto isolado em build e testa o pacote com chimera-run 414da0c9. O script compara as duas imagens, verifica o retorno dos três inicializadores, a entrada do executável, a mensagem de boas-vindas e o início de FIOS2. Uma parada depois disso pode passar no teste. O log informa qual função foi solicitada. O teste compara os dois domínios e uma captura após restaurar o estado. Para o ZIP de cinco arquivos, use `-LinkOnly`. O script `test-invalid.ps1` verifica a rejeição de mídia sem param.sfo.

| Domínio | Formato | Bytes | SHA-256 |
| --- | --- | ---: | --- |
| BOOT | G3PROBE2 | 19.870.319 | `04107DEA11AC7533E23FDF3E1721B130B0BB812DEB6A05D9AD8DAFEF08540F86` |
| LINK | G3PROBE5 | 26.958.584 | `96A212AE05E70C2FE6E6839217C8686E06CF9C7C14AFE9B83B9B6A90231E14A1` |

O linker compara NID, biblioteca, módulo e versões. A imagem ligada tem 13 segmentos, 26.735 realocações, 1.116 importações e 307 ligações nativas. O runtime confere o SHA-256 de G3PROBE5 antes de executar, copia a imagem para memória do miniBox, adapta os 37 acessos ao ponteiro de thread e inicializa os módulos em ordem. As importações restantes usam os serviços disponíveis no guest. Uma função sem implementação registra o nome e o endereço do chamador.

## Compilação e limitações

O workflow compila em Ubuntu 24.04 com [miniBox d6750696](https://github.com/ToolAssisted-run/chimera-common-minibox/tree/d675069680e060c1307453bc2833b99f3006594e), miniz 3.0.2 e [wipeout_pc fc68fb78](https://github.com/AbdelmoumenDeghbouche/wipeout_pc/tree/fc68fb78344cd6b3b83878101f697ad192078caa). O build seleciona trechos dos serviços desse commit por linha. Revise os intervalos ao atualizar o upstream. O código de inicialização gráfica segue as interfaces GNM e VideoOut da versão de shadPS4 incluída no port.

A leitura de arquivos compactados mantém um cursor Deflate por descritor. Voltar a uma posição anterior exige reiniciar a descompressão. A inspeção inicial dos PSARC verifica tamanho e cabeçalho, sem validar todo o conteúdo. Ainda faltam suporte completo a mapeamentos e liberação de memória, processamento gráfico, áudio, entrada por quadro e sincronização para TAS. As chamadas de relógio do guest e as leituras diretas do contador da CPU podem divergir. A execução não tem garantia de determinismo. O tamanho do estado de diagnóstico não prevê o de uma corrida.
