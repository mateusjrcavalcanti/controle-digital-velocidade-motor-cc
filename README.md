# ⚙️ Projeto e Implementação de um Controlador Digital de Velocidade para Motor CC pelo Lugar das Raízes e pela Transformação de Tustin

![C11](https://img.shields.io/badge/C11-Firmware-00599C?logo=c&logoColor=white)
![STM32](https://img.shields.io/badge/STM32-H723VGT6-03234B?logo=stmicroelectronics&logoColor=white)
![React](https://img.shields.io/badge/React-19-61DAFB?logo=react&logoColor=111827)
![TypeScript](https://img.shields.io/badge/TypeScript-7-3178C6?logo=typescript&logoColor=white)
![Vite](https://img.shields.io/badge/Vite-8-646CFF?logo=vite&logoColor=white)

**Controle Digital de Velocidade de Motor CC** é um projeto da disciplina **Sistemas de Controle II**, do curso de **Engenharia de Computação** da **UNIVASF** (Universidade Federal do Vale do São Francisco). A equipe utiliza uma **STM32H723VGT6** para controlar a velocidade do motor de corrente contínua da **PICDEM DM163029**.

O trabalho percorre a cadeia de controle: identificação da planta, projeto do controlador em tempo contínuo pelo **lugar das raízes**, discretização pela **transformação de Tustin** e avaliação da resposta do motor. Uma interface web guia os ensaios, recebe os dados de telemetria pela porta serial virtual (USB CDC) e organiza os resultados de cada execução.

## ✨ Propósito

- Aplicar os conceitos de Sistemas de Controle II a uma planta física.
- Relacionar o modelo contínuo do motor com o projeto pelo lugar das raízes.
- Transformar o controlador para o domínio discreto e executá-lo na STM32.
- Repetir ensaios, comparar referência e velocidade medida e preservar os dados de cada sessão.
- Disponibilizar os resultados selecionados para consulta em um site estático no GitHub Pages.

## 🎯 Como Funciona

1. **Identificação:** o motor recebe um degrau de duty; a STM32 registra a velocidade e ajusta um modelo contínuo $G(s)$.
2. **Projeto contínuo:** o lugar das raízes orienta a escolha dos polos e dos ganhos do controlador.
3. **Discretização:** a transformação de Tustin produz os coeficientes do controlador digital para o período de amostragem da malha.
4. **Validação:** a STM32 executa o controle, enquanto a interface apresenta a referência, a RPM medida e o histórico da sessão.

Os cálculos e a atuação ficam no microcontrolador. A interface usa **Web Serial** para enviar comandos e receber respostas; ela não substitui o controlador. Cada experimento tem um identificador e pode ser aberto diretamente pela sua URL. Sessões locais ficam no navegador, e resultados escolhidos para o site são reunidos em `data/publicados.json`.

A fundamentação das etapas está em [Metodologia de controle](docs/metodologia.md).

## 🛠️ Tecnologias Utilizadas

| Área | Tecnologias e componentes |
|---|---|
| Planta | Motor CC, driver e sensor óptico da PICDEM DM163029 |
| Plataforma | WeAct Studio STM32H723VGT6; PWM, captura de pulsos e USB CDC |
| Firmware | C11, identificação, lugar das raízes, Tustin, PID e supervisão de segurança |
| Interface | React, TypeScript, Vite, Tailwind CSS e Web Serial API |
| Dados | IndexedDB para sessões locais; JSON para ensaios publicados; exportação JSON/CSV |
| Ferramentas | Make, CMake, GNU Arm, `dfu-util` e console serial opcional em Python |

A gravação do firmware usa a **USB-C da WeAct em modo DFU**. A mesma conexão opera depois como porta serial virtual para os comandos e a telemetria.

## 📁 Estrutura e Documentação

```text
controle-motor-stm32/
├── firmware/              # Periféricos, controle, segurança e protocolo serial
├── web/                   # Interface dos experimentos e histórico
├── data/publicados.json   # Ensaios selecionados para o site
├── tools/                 # Console serial e preparação dos dados públicos
├── docs/                  # Materiais, ligações, arquitetura, método e operação
├── Makefile               # Instalação, testes, build e gravação
└── README.md
```

- [Materiais](docs/materiais.md): placas, alimentação, interface elétrica e instrumentos.
- [Ligações](docs/ligacoes.md): sinais entre STM32 e PICDEM e verificações antes de energizar o motor.
- [Arquitetura](docs/arquitetura.md): responsabilidades do firmware, da interface e do histórico.
- [Metodologia de controle](docs/metodologia.md): identificação, lugar das raízes, Tustin e validação.
- [Execução e registros](docs/uso.md): preparação, gravação, interface, console serial e publicação de ensaios.
- [Firmware](firmware/README.md) e [interface web](web/README.md): detalhes específicos de cada módulo.

## 🚀 Como Executar Localmente

Na raiz do repositório, com Node.js, pnpm, GCC, `make`, a toolchain GNU Arm e `dfu-util` disponíveis:

```bash
make setup          # Prepara e verifica o ambiente
make test-native    # Executa os testes C no computador
make firmware       # Compila para a STM32
make flash          # Grava pela USB-C com a placa em modo DFU
make dev            # Abre a interface em http://localhost:5173
```

Para entrar em DFU: **segure `BOOT0` → pressione e solte `NR` → solte `BOOT0`**. A interface requer um navegador compatível com Web Serial, como Chrome ou Edge, e a escolha da porta USB deve ser feita pelo usuário. O procedimento completo está em [Execução e registros](docs/uso.md).

## 👥 Equipe

Projeto realizado pelos mesmos discentes de Engenharia de Computação do trabalho [Modelagem no Domínio do Tempo](https://github.com/mateusjrcavalcanti/modelagem-no-dominio-do-tempo):

<table>
  <tr>
    <td align="center" width="200px"><a href="https://github.com/HellianP"><img src="https://github.com/HellianP.png" width="100px" alt="Hellian"/><br/><sub><b>Hellian</b></sub></a><br/><a href="https://github.com/HellianP"><code>@HellianP</code></a></td>
    <td align="center" width="200px"><a href="https://github.com/mateusjrcavalcanti"><img src="https://github.com/mateusjrcavalcanti.png" width="100px" alt="Mateus Junior"/><br/><sub><b>Mateus Junior</b></sub></a><br/><a href="https://github.com/mateusjrcavalcanti"><code>@mateusjrcavalcanti</code></a></td>
    <td align="center" width="200px"><a href="https://github.com/pauloh-fm"><img src="https://github.com/pauloh-fm.png" width="100px" alt="Paulo Henrique"/><br/><sub><b>Paulo Henrique</b></sub></a><br/><a href="https://github.com/pauloh-fm"><code>@pauloh-fm</code></a></td>
  </tr>
</table>
