# wipeout-recomp para Chimera

Não ofereço suporte nem me responsabilizo pelo uso do código.

**Carregador experimental. O jogo ainda não executa.** O pacote contém um guest miniBox x86-64. Toda a preparação ocorre dentro do Chimera. Não há modo LIVE, processo auxiliar, captura de janela ou comunicação com o port de Windows.

## Teste no Chimera de 12/12

1. Use o pacote `wipeout-recomp.chimeraCore` do artefato `wipeout-recomp-x86_64` em Actions.
2. Coloque o pacote em `cores` do Chimera 414da0c9. Em New Project escolha Game e WipEout Omega Collection (loader only).
3. Em Game ZIP selecione o ZIP64 da sua cópia europeia 01.07. O carregador reconhece os arquivos na raiz ou sob `CUSA07671/`. O perfil corresponde ao conteúdo CUSA05670, independentemente do nome do ZIP.
4. A tela inicial relata a preparação. A alterna entre resumo e detalhes técnicos. Não há controles de corrida, som ou vídeo do jogo.

O leitor abre o ZIP diretamente, confere tamanhos e CRCs de param.sfo, libc.prx e eboot.bin, verifica a rotina _init_env e lê oito bytes de cada um dos nove PSARC. A amostragem não verifica o conteúdo integral desses arquivos. O leitor fecha o ZIP após a inspeção. Acesso aleatório durante uma corrida ainda exigirá uma estratégia de leitura para os membros grandes em Deflate.

## Verificação local

O script `test.ps1` usa exclusivamente o chimera-run da instalação de 12/12. Passe o caminho do ZIP em `-Zip` e o pacote em `-Core`. Os resultados ficam em uma pasta nova sob `build`. A opção `-Reference` aceita o boot.bin de referência já produzido pelo port para comparação de SHA-256. Sem ela, o script usa o hash esperado da versão testada. O core nunca lê essa referência.

O domínio BOOT contém o arquivo G3PROBE2 completo, com segmentos, nomes dos símbolos importados, realocações e imagem de memória. O teste também alterna a página com A e compara a captura e BOOT após restaurar o estado em outro processo do runner.

## Limites e dependências

A preparação segue [scripts/prepare.py do wipeout_pc](https://github.com/AbdelmoumenDeghbouche/wipeout_pc/blob/fc68fb78344cd6b3b83878101f697ad192078caa/scripts/prepare.py). O próximo estágio do port é a ligação dos módulos em G3PROBE5. Ainda faltam a ligação, os serviços de sistema, o tratamento de memória e threads, a integração da GPU, o áudio e a sincronização por quadro. O runtime de desktop depende das APIs do sistema hospedeiro, inclusive para a memória local de cada thread. Essas partes precisam ser adaptadas ao miniBox antes de executar o código do jogo. Não há garantia de determinismo ou suporte a TAS de gameplay.

O GitHub Actions compila com miniBox d6750696, miniz 3.0.2 e DejaVu Sans Mono. O repositório e o artefato não incluem os arquivos do jogo, dumps ou saves. Mantenha-os fora do Git.

## Resultado do carregador

O [build 0f6f8c6](https://github.com/TempestWay/chimera-core-wipeout-recomp/actions/runs/52674510084) foi testado no runner Windows 414da0c9 com um ZIP de 25.418.845.606 bytes. A criação do projeto e cada nova abertura podem levar vários minutos para ler a mídia. A mídia fica separada do estado.

| Verificação | Resultado |
| --- | --- |
| ZIP incompleto em `test-invalid.ps1` | Recusado por falta de sce_sys/param.sfo |
| PSARC | 9 tamanhos e cabeçalhos conferidos |
| G3PROBE2 | 3 segmentos, 823 importações e 24.280 realocações |
| BOOT | 19.870.319 bytes, SHA-256 idêntico ao boot.bin do port |
| Entrada A | A captura mudou entre as duas páginas |
| Savestate do carregador | 2.226.142 bytes. BOOT e captura idênticos após restaurar em outro processo. Sem medição de gameplay. |

SHA-256 de BOOT, reproduzido dentro do miniBox

```
04107DEA11AC7533E23FDF3E1721B130B0BB812DEB6A05D9AD8DAFEF08540F86
```

## Referência do próximo estágio

A cópia testada usa o perfil europeu de [game_profiles.py](https://github.com/AbdelmoumenDeghbouche/wipeout_pc/blob/fc68fb78344cd6b3b83878101f697ad192078caa/scripts/game_profiles.py). A ligação precisa incluir, nesta ordem, libc.prx, libSceFios2.prx e libSceNpToolkit2.prx, com a reserva de 4097 × 0x360 bytes arredondada para 64 KiB. O perfil usa três módulos, enquanto a chamada padrão de link_modules.py usa dois.

A referência local boot-linked.bin tem 13 segmentos, 26.735 realocações, 1.116 importações e 307 ligações. Seu SHA-256 é `96A212AE05E70C2FE6E6839217C8686E06CF9C7C14AFE9B83B9B6A90231E14A1`. O port reportou 37 acessos à memória local das threads adaptados. A rotina patch_tcb_loads em src/probe.c pressupõe uma posição no TEB do Windows. A integração terá de preservar o contexto que o miniBox mantém em gs:0x18 e o TLS do próprio guest. Um segundo teste deverá comparar G3PROBE5 antes das adaptações de execução específicas do miniBox.
