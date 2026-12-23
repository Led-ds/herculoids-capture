# Plano de Homologação Física — Adaptador RTL-SDR (Pós-HC-007)

> **Aviso**: a implementação do adaptador `RtlSdrSampleSource` em HC-007 foi validada exclusivamente com driver simulado (`FakeRtlSdrDriver`) e build offline (`HERCULOIDS_ENABLE_RTLSDR=OFF`). A homologação física depende da aquisição/conexão futura de hardware e **não** foi executada nesta etapa.

## Pré-requisitos
1. Instalar `librtlsdr-dev` no host Linux e compilar com `-DHERCULOIDS_ENABLE_RTLSDR=ON`.
2. Configurar regras `udev` para acesso USB sem `root`.
3. Dispor de receptor RTL-SDR compatível (ex.: RTL2832U + R820T2/R828D) e carga casada de 50 Ω / gerador de sinal de referência (sem transmissão RF).

## Roteiro de Ensaios Físicos (Quando Hardware Estiver Disponível)
1. **Enumeração**: executar `herculoids-capture list-devices --json` e confirmar fabricante, produto e serial.
2. **Parâmetros aplicados**: executar `acquire` em taxa conhecida (ex.: `2.048 Msps` ou `2.4 Msps`) e comparar frequência/ganho/ppm solicitados vs aceitos pelo driver.
3. **Sinal de referência conhecido**: injetar tom de referência fraco em deslocamento conhecido, verificar sessão com `herculoids-capture verify` e processar no `spaceGhost-spectrum` conferindo frequência relativa e ausência de inversão I/Q.
4. **Estabilidade e backpressure**: captura contínua de 5–15 minutos monitorando `observable_dropped_blocks`, RSS e throughput.
5. **Desconexão física e `SIGINT`**: desconectar o dongle em voo e testar `Ctrl+C`, confirmando encerramento limpo sem promover sessão parcial.
6. **Bias-tee desligado**: confirmar com multímetro/inspeção que nenhuma alimentação DC é aplicada automaticamente à porta RF.
