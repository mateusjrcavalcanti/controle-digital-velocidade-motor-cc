# Execução e registros

## Preparar o ambiente

Na raiz do repositório:

```bash
make setup
make test-native
make test-cmake
make firmware
```

`make setup` instala ferramentas pelo APT/sudo, instala dependências web por `pnpm install --frozen-lockfile` e verifica o ambiente. Se as ferramentas do sistema já estiverem disponíveis, `make deps` instala apenas as dependências do projeto.

## Gravar e conectar

1. Conectar a WeAct pelo cabo USB-C.
2. Entrar em DFU: segurar `BOOT0`, pressionar e soltar `NR`, soltar `BOOT0`.
3. Executar `make flash`.
4. Iniciar a interface com `make dev` e abrir `http://localhost:5173` em navegador compatível com Web Serial.
5. Na página inicial, criar um experimento e selecionar a porta USB CDC quando for iniciar o ensaio.

No Linux, a porta virtual aparece como `/dev/ttyACM*`. O usuário do navegador precisa ter permissão de acesso à porta. Consulte [firmware/README.md](../firmware/README.md) para o procedimento DFU e os sinais do LED.

## Sessões e publicação

Cada novo experimento cria uma sessão local no IndexedDB. A tabela inicial permite visualizar uma sessão pelo ID e exportar JSON/CSV. A consulta de sessões salvas não exige placa conectada.

Para acrescentar um ensaio revisado ao histórico do site:

```bash
python3 tools/publicar_experimento.py caminho/experimento.json --title "Ensaio de velocidade 1"
```

O comando altera somente `data/publicados.json`. Revisar o conteúdo antes de fazer commit e push. Os dados locais não publicados podem ficar em `experimentos-locais/`, pasta ignorada pelo Git.

## Operação serial sem navegador

```bash
python3 -m pip install -r tools/requirements.txt
python3 tools/serial_lab.py /dev/ttyACM0 --log experimentos-locais/ensaio.jsonl
```

O console envia quadros do mesmo protocolo JSON Lines, mantém heartbeat e registra comandos e respostas. Não usar o console e a interface web simultaneamente na mesma porta. Encerrar o console envia `STOP`, mas isso não substitui o corte físico da alimentação.
