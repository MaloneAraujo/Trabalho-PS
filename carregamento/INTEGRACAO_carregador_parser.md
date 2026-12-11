# Integração da parte do parser

## Arquivos desta entrega

Copie somente estes três arquivos para o repositório:

- `carregamento/carregador_parser.h`
- `carregamento/carregador_parser.c`
- `testes/teste_carregador_parser.c`

## Dependência de outro integrante

O código inclui `carregador_interno.h`, que pertence ao Malone de acordo com o relatório. A implementação foi escrita para o contrato da página 5 do PDF, especialmente os tipos `FormatoObjeto`, `EntradaRelocacao` e `ObjetoLido`.

O arquivo `apoio_teste/carregador_interno.h` incluído neste pacote é somente um cabeçalho temporário para compilar e testar o parser enquanto o cabeçalho verdadeiro ainda não está disponível. **Não copie esse arquivo para `carregamento/` e não o envie como se fosse o arquivo do Malone.** Quando o cabeçalho verdadeiro estiver em `carregamento/`, ele será usado automaticamente pelo compilador.

## Compilação
```bash
gcc -std=c11 -Wall -Wextra -Wpedantic -Werror -O2 \
  -Iapoio_teste -Icarregamento \
  testes/teste_carregador_parser.c \
  carregamento/carregador_parser.c \
  -o teste_carregador_parser
./teste_carregador_parser
```

## Observação sobre o RBM

O relatório define que cada bit do registro B marca um campo absoluto (0) ou relativo (1), mas não detalha no próprio texto a ordem dos bits e o espaçamento entre os campos. Para tornar o parser testável, esta implementação usa a convenção: primeiro bit = bit mais significativo do primeiro dígito hexadecimal; cada posição representa um campo e o próximo campo começa após `ceil(nibbles/2)` bytes. O integrante que escrever o gerador `SICXE-RBM-1` deve confirmar que usa a mesma convenção.

## Responsabilidade de integração

O `Makefile` não foi alterado, pois o relatório atribui esse arquivo ao Vitor. Depois que o teste individual estiver aprovado, o responsável pelo build pode adicionar o alvo do parser ao sistema geral de testes.
