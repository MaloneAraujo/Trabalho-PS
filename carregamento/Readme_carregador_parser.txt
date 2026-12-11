Parte feita pelo Gabriel Silveira

como compilar isoladamente:

```bash
gcc -std=c11 -Wall -Wextra -Wpedantic -Werror -O2 \
  -Iapoio_teste -Icarregamento \
  testes/teste_carregador_parser.c \
  carregamento/carregador_parser.c \
  -o teste_carregador_parser
./teste_carregador_parser
```

AVISO IMPORTANTE PARA O MALONE:
    para verificar se a minha parte está funcionando perfeitamente tive que usar um código que depende de um código teu que ainda fará. por isso tem uma pasta
    chamada "apoio_teste" com o arquivo "carregador_interno.h" que é a base que usei. Pode excluir perfeitamente essa pasta e implementar a sua versão
    foi apenas para eu ter a minha base funcionando.