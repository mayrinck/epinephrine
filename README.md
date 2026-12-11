# Epinephrine

Ferramenta **all-in-one** de otimização e configuração de sistema para gamers no Linux, construída com **GTK 4**, **libadwaita** e **C17**.

O Epinephrine reúne monitoramento de hardware, tuning de performance e configuração de recursos como **Gamescope** e **Gamemode** em uma única interface moderna (GNOME/Adwaita), com suporte a temas e traduções.

## Funcionalidades

### Overview (Dashboard)
- **Gaming Score** (0.0 – 11.0): classifica o sistema comparando CPU, GPU, RAM e monitor contra uma máquina de referência.
- Monitoramento em tempo real de **CPU**, **RAM**, **GPU/VRAM**, **Vulkan** e **video driver/kernel module**.
- Informações de **armazenamento** (discos e uso).
- Atalho para **lançamento rápido de jogos recentes**.

### Game Library (Biblioteca de Jogos)
- Importação automática de jogos a partir de:
  - **Steam** (parse de `libraryfolders.vdf`)
  - **Heroic Games Launcher**
  - **Lutris**
  - **Bottles** (`programs.yml` / diretório `programs`)
- Card por jogo com ícone, tempo de jogo, FPS médio, espaço para comandos de inicialização e botão de **play**.

### Hardware Control (Controle de Hardware)
- Layout de dois painéis com **divisor gradiente** usando a cor accent do tema.
- **GPU**: informações detalhadas, monitor de uso/temperatura, e gerenciamento por recurso detectado:
  - Performance level, power profile, power limit, Frame Rate Target Control
  - AMD Radeon Chill, Anti-Lag, Variable Rate Shading, Zero RPM fan
  - Controle de ventoinha, e gerenciamento NVIDIA (via `nvidia-smi`)
- **Placa-mãe**: fabricante/modelo, BIOS, chipset, SMBus.
- **RAM**: módulos (DIMMs), total/usado, tecnologia e frequência.
- **CPU**: governor, frequência min/máx, arquitetura, cores.
- **Teclado**: informação do dispositivo, numlock/capslock/scrolllock, repetição de teclas, layout e backlight.
- **Mouse**: velocidade, perfil de aceleração, scroll natural (libinput/gsettings/xinput) e configuração especial para dispositivos gamer como o mouse **Logitech G300s**:
  - Perfis on-board (F3/F4/F5), DPI, polling rate, cor de LED e remapeamento de botões (G1–G9).
  - Suporte a **ratbagd** via D-Bus API para configuração quando disponível.
  - Perfis de fábrica restauráveis (MMO, FPS, Produtividade).
- **Controles (joystick)**: teste em tempo real com visual de botões/analógicos (layouts padrão e arcade), indicadores de input, botões extras (M1–M4) detectados por `EVIOCGBIT`, e nome/URL vindos de banco de dados.
- **Bluetooth / Wireless** (portado do **BluFixer**): adaptadores USB Bluetooth e híbridos WiFi+Bluetooth entram na lista de dispositivos com ícone próprio e uma página de detalhe contendo:
  - **Device Tech Sheet**: nome, fabricante possível (por VID), Hardware ID, versão Bluetooth (via `bluetoothctl` → `btmgmt` → `hciconfig`), tecnologia da placa, versão WiFi, faixa de rede, licença PlayStation e link para o manual do produto (regras de VID:PID idênticas ao BluFixer).
  - **System Fixes**: *energy fix* (CSR), modo dual (Barrot/generic), pareamento legacy e ERTM — todos revertíveis.
  - **Exclusive Fixes**: firmware Realtek RTL8761B (instalação local da base embutida ou download da fonte oficial, com diálogo de preferência e "Remember my choice"), regra udev do dongle Guitar Hero Live (`12ba:0100`) e firmware Broadcom/Cypress `b43` (pacote do gerenciador detectado).
  - **Immediate Actions**: `rfkill unblock` + `bluetoothctl power on`, usuário no grupo `lp`, limpeza do cache em `/var/lib/bluetooth` (com confirmação) e restart do serviço Bluetooth.
  - Cada correção tem um botão **info** com diálogo explicativo (o que é, por que causa o problema e qual comando é executado) traduzido em **en/pt/es**, e os comandos são executados pelo helper privilegiado em uma thread, com toast de sucesso ou overlay de erro padrão.

#### Recursos ASUS (detectados automaticamente em máquinas ASUS)
As opções exclusivas **não formam um grupo à parte**: elas aparecem dentro dos grupos já existentes de cada dispositivo, e cada uma carrega um selo em pílula **ASUS** para se destacar.
- **Placa-mãe** (em *Motherboard Management*): atributos de firmware (`asus-armoury`) como switches/valores da BIOS, limite de carga da bateria (20–100% + "carregar 100% uma vez") e informações ao vivo (ciclos, saúde, temperatura).
- **CPU** (em *CPU Management*): perfis da plataforma (`platform_profile` ou `throttle_thermal_policy` — silencioso/equilibrado/desempenho), troca automática para perfil econômico na bateria e sincronização opcional do `energy_performance_preference`.
- **GPU** (em *GPU Management*): *Graphics Mode* falando com o daemon **supergfxd** via D-Bus (Hybrid, Integrated, VFIO, MUX ASUS, eGPU…), com aviso de logout/reinício quando exigido e botão de instalação do `supergfxctl` se ausente.
- **Teclado** (em *Lighting Controls*): modos embutidos do Aura RGB (estático, respiração, onda arco-íris…), zonas, cores primária/secundária, velocidade, direção e brilho — escrito diretamente no teclado via `hidraw` (módulo `epi-hidraw`), sem depender de daemon.
- **Ventoinhas**: cada leitura de RPM aparece no grupo do hardware que ela controla (drivers `xe`/`amdgpu`/`nvidia` na GPU, `k10temp`/`coretemp`/`zenpower` na CPU, `asus`/`ec`/`nct*` na placa-mãe).
- Nenhuma dessas opções aparece em máquinas não-ASUS: a interface permanece exatamente a mesma de antes.

### Utilities (Utilitários)
- **Gamescope**: gerador visual de comando (`--nested`, resolução, refresh, HDR, scaler/filter, sharpness, VRR, backend, ReShade, e muito mais), com copiar/salvar/restaurar.
- **GameMode**: configuração de `gamemode.ini` (governors, renice, frequência CPU, scripts start/end, tweaks de desktop, etc.).
- **MangoHud**: configuração do overlay (FPS, temps, posição, tamanho de fonte, histograma, custom text, etc.).
- Se o utilitário não estiver instalado, o app oferece um botão de **instalação** usando o gerenciador de pacotes detectado (`apt`/`dnf`/`pacman`/`zypper`/`xbps`) via `pkexec`.

### Settings (Configurações)
- **Tema**: sistema, libadwaita ou Breeze.
- **Cor de destaque**: seguir a GPU detectada, ou forçar AMD/Intel/NVIDIA/Tux.
- **Idioma**: português do Brasil (`pt_BR`), inglês (`en_US`) e espanhol (`es_ES`).

### Sistema de Erros Padronizado
- Toast com resumo do erro e botão **"Details"**.
- Ao clicar em "Details", abre um overlay com:
  - Explicação detalhada do erro.
  - Output de terminal (quando disponível).
  - Botões **"Copy Error"** e **"OK"**.

### Banco de dados de hardware (INDEX)
O app carrega bancos de dados em Markdown (compilados como recursos) para exibir nome, URL oficial e specs dos dispositivos detectados:
- `database/GPU_INDEX.md` — specs, VRAM e data de lançamento de GPUs.
- `database/JOY_INDEX.md` — controles (nome, categoria, URL, features).
- `database/KEYBOARD_INDEX.md` — teclados.
- `database/MOUSE_INDEX.md` — mouses (inclui fabricante, ano de lançamento).

Também consulta o banco **usb.ids** do sistema (`/usr/share/hwdata/usb.ids`) com refresh assíncrono via `curl`, usado como fallback de nomeação de dispositivos USB.

## Dependências

### Compilação (build)
| Dependência | Versão mínima |
|---|---|
| Meson | >= 1.0.0 |
| GTK 4 (`gtk4`) | >= 4.10 |
| libadwaita (`libadwaita-1`) | >= 1.4 |
| fontconfig | — |
| Compilador C com suporte a C17 (GCC, Clang) | — |

### Fedora
```sh
sudo dnf install meson gtk4-devel libadwaita-devel fontconfig-devel
```

### Ubuntu/Debian
```sh
sudo apt install meson libgtk-4-dev libadwaita-1-dev libfontconfig1-dev
```

### Arch
```sh
sudo pacman -S meson gtk4 libadwaita fontconfig
```

### Runtime (opcional, recursos são habilitados quando detectados)
| Programa | Função |
|---|---|
| `gamescope` | Aba Gamescope do Utilities |
| `gamemoderun` / `gamemoded` | Aba GameMode do Utilities |
| `mangoapp` / `mangohud` | Aba MangoHud do Utilities |
| `gsettings` (GNOME) ou `xinput` (X11) | Aplicar configurações de mouse |
| `openrgb` | Editar iluminação no OpenRGB |
| `libinput` | Detecção de DPI do mouse |
| `nvidia-smi` | Gerenciamento de GPU NVIDIA |
| `ratbagd` | Configuração de mice gamer via D-Bus |
| `supergfxd` | Gerenciamento de modo de GPU (Graphics Mode) em ASUS |
| `pkexec` | Operações privilegiadas (instalação de utilitários, tuning) |
| `curl` | Refresh do banco usb.ids |

## Build

```sh
meson setup builddir
meson compile -C builddir
```

O binário será gerado em `builddir/src/epinephrine`.

Para executar diretamente do build:
```sh
./builddir/src/epinephrine
```

Consulte [BUILDING.md](BUILDING.md) para instruções detalhadas de build (incluindo builds com Address Sanitizer), instalação e limpeza.

## Estrutura do projeto

```
epinephrine/
├── meson.build                 # Configuração do Meson
├── data/                       # UI XML (GResources), ícones, fonts, desktop/metainfo
│   └── ui/                     # Páginas em formato GTK Builder (.ui)
├── database/                   # Bancos de dados INDEX (GPU, JOY, KEYBOARD, MOUSE)
├── lang/                       # Traduções (en_US.md, pt_BR.md, es_ES.md)
├── src/
│   ├── main.c, application.c   # Bootstrap da aplicação
│   ├── window.c                # Janela principal, abas e sistema de erros
│   ├── command-builder.c       # Gerador de comando do Gamescope
│   ├── epi-privilege.c         # Execução privilegiada via pkexec
│   ├── epi-ratbagd.c/h         # Integração com ratbagd via D-Bus
│   ├── epi-hidraw.c            # Helper root para escrita em hidraw (Aura RGB)
│   ├── epi-asus.c/h            # Detecção de capacidades ASUS (DMI/WMI/Aura)
│   ├── epi-supergfx.c/h        # Cliente D-Bus do supergfxd (modo de GPU)
│   ├── epi-i18n.c/h            # Internacionalização
│   ├── usb-ids.c               # Banco usb.ids (sistema + refresh online)
│   └── pages/                  # Páginas do app (dashboard, games, hardware, ...)
└── BUILDING.md                 # Guia de build detalhado
```

## Créditos e licenças de terceiros

O suporte ASUS foi implementado a partir da interface pública de projetos
abertos, sem cópia de código. Consulte [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)
para a lista completa (asusctl e supergfxctl — MPL-2.0; ArmouryCrate-Linux — MIT)
e o que foi derivado de cada um.

## Como contribuir

### Adicionar um dispositivo ao banco de dados
1. Descubra o `VID:PID` com `lsusb` (ou `dmesg | grep -i "input:"` para teclados).
2. Encontre a página oficial do produto na internet (página do fabricante).
3. Abra um pull request adicionando a linha à tabela do INDEX correspondente em `database/`:
   - **GPU**: `GPU_INDEX.md` (nome exibido por `vulkaninfo`, VRAM, URL, specs, data de lançamento).
   - **Controle**: `JOY_INDEX.md` (nome, VID:PID, categoria, URL, features, conexão, botões).
   - **Teclado**: `KEYBOARD_INDEX.md` (nome, VID:PID, keyset, URL, features, conexão).
   - **Mouse**: `MOUSE_INDEX.md` (nome, VID:PID, URL, fabricante, ano de lançamento, número de botões).

### Traduções
Os arquivos de tradução estão em `lang/` como Markdown com tabelas key-text.
- Cada arquivo contém uma tabela com coluna `Chave` e `Texto`.
- Novas strings devem ser adicionadas a todos os arquivos de idioma.
- Strings do código usam `tr()` ou `epi_i18n_get()`.
- Strings em arquivos `.ui` são traduzidas via `epi_i18n_apply_widgets()`.

### Código
- Padrão da linguagem: **C17**.
- O código usa **GTK 4** com **Builder (.ui)** e **libadwaita** (widgets `Adw`).
- Mantenha o padrão das páginas existentes (cada página tem `page-<nome>.c`/`.h` e um arquivo `.ui` em `data/ui/`).
- Os INDEX files são parseados como recursos compilados (ver `load_controller_index` em `page-hardware.c` como referência).
- Erros devem usar `dashboard_show_error_toast(short_msg, details)` para padronização.

## Autor

**Renan Mayrinck** — [renanmayrinck.com](https://www.renanmayrinck.com) — [Apoie via LiberaPay](https://liberapay.com/RenanMayrinck/)

## Licença

MIT — veja o arquivo `meson.build` (`license: 'MIT'`). 
Creditos para: Renan Mayrinck, Emerson Lourenço.

### AI notice

This project was built with **Opencode**, an AI coding assistant. The code is fully functional, but may not follow the best practices adopted by professional developers. Contributions and suggestions are welcome via [pull requests or issues](https://github.com/mayrinck/epinephrine/issues).
