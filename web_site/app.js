const connectButton = document.querySelector("#connect-button");
const homeButton = document.querySelector("#home-button");
const clearLogButton = document.querySelector("#clear-log");
const connectionStatus = document.querySelector("#connection-status");
const connectionLabel = document.querySelector("#connection-label");
const serialLog = document.querySelector("#serial-log");
const browserNote = document.querySelector("#browser-note");
const deviceCard = document.querySelector(".device-card");
const pageTitle = document.querySelector("#page-title");
const workspaceEyebrow = document.querySelector("#workspace-eyebrow");
const appGrid = document.querySelector(".app-grid");
const selectionPanel = document.querySelector("#selection-panel");
const selectionTitle = document.querySelector("#selection-title");
const selectionDescription = document.querySelector("#selection-description");
const selectionCommand = document.querySelector("#selection-command");
const selectionMark = document.querySelector(".selection-mark");
const screenModeLabel = document.querySelector("#screen-mode-label");
const screenMirror = document.querySelector("#screen-mirror");
const mirrorTitle = document.querySelector("#mirror-title");
const mirrorMode = document.querySelector("#mirror-mode");
const mirrorViews = [...document.querySelectorAll(".mirror-view")];
const mirrorQr = document.querySelector("#mirror-qr");
const qrActionButtons = document.querySelector("#qr-action-buttons");
const qrBackButton = document.querySelector("#qr-back-button");
const qrGenerateButton = document.querySelector("#qr-generate-button");
const qrEntryPanel = document.querySelector("#qr-entry-panel");
const qrGeneratingPanel = document.querySelector("#qr-generating-panel");
const qrResultPanel = document.querySelector("#qr-result-panel");
const qrAmount = document.querySelector("#qr-amount");
const qrResultAmount = document.querySelector("#qr-result-amount");
const qrKeyButtons = [...document.querySelectorAll("[data-qr-key]")];
const appCards = [...document.querySelectorAll(".app-card")];
const MAX_AMOUNT_CENTS = 99999999;

let serialPort = null;
let serialReader = null;
let serialWriter = null;
let readTask = null;
let currentScreen = "HOME";
let qrStage = "ENTRY";
let qrAmountCents = 0;
let qrMatrix = null;
let qrMatrixBuffer = null;
let qrMatrixRows = new Set();

function logMessage(message, type = "info") {
  const row = document.createElement("p");
  const time = document.createElement("span");
  const content = document.createElement("span");
  time.className = "log-time";
  content.className = `log-${type}`;
  time.textContent = new Date().toLocaleTimeString("es-MX", { hour12: false });
  content.textContent = message;
  row.append(time, content);
  serialLog.append(row);
  serialLog.scrollTop = serialLog.scrollHeight;

  while (serialLog.children.length > 40) {
    serialLog.firstElementChild.remove();
  }
}

function setConnectionStatus(connected, message) {
  connectionStatus.classList.toggle("connected", connected);
  connectionLabel.textContent = message;
  connectButton.textContent = connected ? "Desconectar" : "Conectar ESP32";
}

function formatAmount(cents) {
  const pesos = Math.floor(cents / 100);
  const centavos = String(cents % 100).padStart(2, "0");
  return `$${pesos}.${centavos}`;
}

function renderQrAmount() {
  const amount = formatAmount(qrAmountCents);
  qrAmount.textContent = amount;
  qrResultAmount.textContent = amount;
}

function renderQrMatrix(matrix) {
  mirrorQr.replaceChildren();
  if (!Array.isArray(matrix) || matrix.length === 0) {
    mirrorQr.setAttribute("aria-label", "Código QR todavía no disponible");
    return;
  }

  const size = matrix.length;
  if (!matrix.every(row => Array.isArray(row) && row.length === size)) {
    throw new Error("La matriz QR recibida no es cuadrada.");
  }
  mirrorQr.style.setProperty("--qr-size", String(size));
  mirrorQr.setAttribute("aria-label", `Código QR de cobro de ${size} módulos`);
  matrix.forEach(row => row.forEach(dark => {
    const cell = document.createElement("span");
    if (dark) cell.className = "dark";
    mirrorQr.append(cell);
  }));
}

function renderQrStage() {
  qrEntryPanel.hidden = qrStage !== "ENTRY";
  qrGeneratingPanel.hidden = qrStage !== "GENERATING";
  qrResultPanel.hidden = qrStage !== "RESULT";
  qrActionButtons.hidden = currentScreen !== "QR";
  qrGenerateButton.disabled = qrStage === "GENERATING";
  qrGenerateButton.textContent = qrStage === "RESULT" ? "NUEVO COBRO" :
    qrStage === "GENERATING" ? "GENERANDO..." : "GENERAR QR";
  if (qrStage === "RESULT") renderQrMatrix(qrMatrix);
}

function applyQrKey(key) {
  if (key === "CLEAR") return 0;
  if (key === "BACK") return Math.floor(qrAmountCents / 10);
  const digit = Number(key);
  if (!Number.isInteger(digit) || digit < 0 || digit > 9) return qrAmountCents;
  if (qrAmountCents > Math.floor((MAX_AMOUNT_CENTS - digit) / 10)) {
    return qrAmountCents;
  }
  return qrAmountCents * 10 + digit;
}

function setSelectedScreen(screen, title, description) {
  appCards.forEach((card, index) => {
    const selected = card.dataset.screen === screen;
    card.classList.toggle("selected", selected);
    if (selected) selectionMark.textContent = String(index + 1).padStart(2, "0");
  });

  if (screen === "HOME") {
    selectionMark.textContent = "00";
    selectionTitle.textContent = "Inicio";
    selectionDescription.textContent =
      "Elige una función para simular la navegación y enviar el comando a la ESP32.";
    selectionCommand.textContent = "SCREEN:HOME";
    return;
  }

  selectionTitle.textContent = title;
  selectionDescription.textContent = description;
  selectionCommand.textContent = `SCREEN:${screen}`;
}

function setScreenModeLabel(label) {
  screenModeLabel.textContent = label;
  mirrorMode.textContent = label;
}

function renderScreen(screen, title, description, modeLabel) {
  const isHome = screen === "HOME";
  if (screen !== currentScreen && screen === "QR") {
    qrAmountCents = 0;
    qrStage = "ENTRY";
    qrMatrix = null;
    renderQrAmount();
  }
  currentScreen = screen;
  setSelectedScreen(screen, title, description);
  deviceCard.dataset.screen = screen;
  workspaceEyebrow.textContent = isHome ? "PANEL PRINCIPAL" : "ESPEJO DEL DISPOSITIVO";
  pageTitle.textContent = isHome ? "¿Qué deseas hacer?" : title;
  appGrid.hidden = !isHome;
  selectionPanel.hidden = !isHome;
  screenMirror.hidden = isHome;
  mirrorViews.forEach(view => {
    view.hidden = view.dataset.mirrorScreen !== screen;
  });
  renderQrStage();
  if (!isHome) mirrorTitle.textContent = title;
  setScreenModeLabel(modeLabel);
}

function showDeviceScreen(screen) {
  if (screen === "HOME") {
    renderScreen("HOME", undefined, undefined, "ESPEJO DEL ESP32");
    return;
  }

  const card = appCards.find(item => item.dataset.screen === screen);
  if (!card) {
    logMessage(`La ESP32 informó una vista desconocida: ${screen}`, "error");
    return;
  }

  renderScreen(screen, card.dataset.title, card.dataset.description, "ESPEJO DEL ESP32");
}

function showLocalScreen(screen, title, description) {
  renderScreen(screen, title, description, "SIMULACIÓN LOCAL");
}

async function writeSerialCommand(command, log = true) {
  if (!serialWriter) throw new Error("Conecta la ESP32 para enviar este comando.");
  await serialWriter.write(new TextEncoder().encode(`${command}\n`));
  if (log) logMessage(`TX  ${command}`, "send");
}

async function sendScreenCommand(screen) {
  const command = `SCREEN:${screen}`;
  if (!serialWriter) {
    logMessage(`Simulación local: ${command}`, "info");
    return;
  }
  await writeSerialCommand(command);
}

async function generateQr() {
  if (qrStage === "RESULT") {
    if (serialWriter) {
      await writeSerialCommand("QR:NEW");
    } else {
      qrAmountCents = 0;
      qrStage = "ENTRY";
      qrMatrix = null;
      renderQrAmount();
      renderQrStage();
    }
    return;
  }

  if (qrAmountCents <= 0) {
    browserNote.textContent = "Ingresa un monto mayor a $0.00.";
    return;
  }
  if (!serialWriter) {
    browserNote.textContent = "Conecta la ESP32 para solicitar un QR real.";
    logMessage("La generación real requiere conectar la ESP32.", "error");
    return;
  }

  qrStage = "GENERATING";
  qrMatrix = null;
  qrMatrixBuffer = null;
  renderQrStage();
  browserNote.textContent = "La ESP32 está solicitando un QR real a Pey...";
  try {
    await writeSerialCommand("QR:GENERATE");
  } catch (error) {
    qrStage = "ENTRY";
    renderQrStage();
    browserNote.textContent = error.message;
    logMessage(`No se pudo solicitar el QR: ${error.message}`, "error");
  }
}

function handleSerialLine(rawLine) {
  const line = rawLine.trim();
  if (!line) return;
  if (!line.startsWith("STATE:QR:ROW:")) {
    logMessage(`RX  ${line}`, line.startsWith("ERR:") ? "error" : "info");
  }

  if (line.startsWith("STATE:SCREEN:")) {
    showDeviceScreen(line.slice("STATE:SCREEN:".length));
  } else if (line.startsWith("STATE:QR:DATA:BEGIN:")) {
    const size = Number(line.slice("STATE:QR:DATA:BEGIN:".length));
    if (!Number.isInteger(size) || size < 1 || size > 121 || size !== qrMatrixBuffer?.length) {
      logMessage("El tamaño de la matriz QR recibida es inválido.", "error");
      qrMatrixBuffer = null;
      qrMatrixRows.clear();
      return;
    }
    qrMatrixRows.clear();
  } else if (line.startsWith("STATE:QR:ROW:")) {
    const [, , , rowText, encoded] = line.split(":");
    const rowIndex = Number(rowText);
    if (!qrMatrixBuffer || !Number.isInteger(rowIndex) || rowIndex < 0 ||
        rowIndex >= qrMatrixBuffer.length || qrMatrixRows.has(rowIndex) ||
        typeof encoded !== "string" ||
        encoded.length !== Math.ceil(qrMatrixBuffer.length / 4)) {
      logMessage("Se recibió una fila QR inválida.", "error");
      qrMatrixBuffer = null;
      qrMatrixRows.clear();
      return;
    }

    const row = [];
    for (const encodedDigit of encoded) {
      const nibble = Number.parseInt(encodedDigit, 16);
      if (!Number.isInteger(nibble)) {
        logMessage("La fila QR contiene un carácter hexadecimal inválido.", "error");
        qrMatrixBuffer = null;
        qrMatrixRows.clear();
        return;
      }
      for (let bit = 0; bit < 4 && row.length < qrMatrixBuffer.length; bit += 1) {
        row.push((nibble & (1 << (3 - bit))) !== 0);
      }
    }
    qrMatrixBuffer[rowIndex] = row;
    qrMatrixRows.add(rowIndex);
  } else if (line === "STATE:QR:DATA:END") {
    if (!qrMatrixBuffer || qrMatrixRows.size !== qrMatrixBuffer.length) {
      logMessage("La transferencia de la matriz QR quedó incompleta.", "error");
      qrMatrixBuffer = null;
      qrMatrixRows.clear();
      return;
    }
    qrMatrix = qrMatrixBuffer;
    qrMatrixBuffer = null;
    qrMatrixRows.clear();
    renderQrStage();
    browserNote.textContent = "QR real generado por la ESP32 y reflejado en el sitio.";
  } else if (line.startsWith("STATE:QR:")) {
    const parts = line.split(":");
    const stage = parts[2];
    const amountText = parts[3];
    const amount = Number(amountText);
    if (!["ENTRY", "GENERATING", "RESULT"].includes(stage) ||
        !Number.isSafeInteger(amount) || amount < 0 || amount > MAX_AMOUNT_CENTS) {
      logMessage(`Estado QR inválido: ${line}`, "error");
      return;
    }
    if (stage === "RESULT") {
      const size = Number(parts[4]);
      if (!Number.isInteger(size) || size < 1 || size > 121) {
        logMessage("El tamaño QR informado por la ESP32 es inválido.", "error");
        return;
      }
      qrMatrixBuffer = Array.from({ length: size }, () => Array(size).fill(false));
      qrMatrixRows.clear();
      qrMatrix = null;
    } else {
      qrMatrixBuffer = null;
      qrMatrixRows.clear();
      qrMatrix = null;
    }
    qrStage = stage;
    qrAmountCents = amount;
    renderQrAmount();
    renderQrStage();
  } else if (line.startsWith("STATE:WIFI:")) {
    const wifiState = line.slice("STATE:WIFI:".length);
    browserNote.textContent = wifiState === "CONNECTED" ?
      "ESP32 conectada a Wi‑Fi." :
      wifiState === "CONFIG_MISSING" ? "Configura Wi‑Fi en arduino_secrets.h." :
        "ESP32 conectando a Wi‑Fi...";
  } else if (line.startsWith("ERR:WIFI")) {
    browserNote.textContent = "La ESP32 no pudo conectar a Wi‑Fi.";
  } else if (line.startsWith("ERR:PEY") || line === "ERR:QR_TOO_LARGE") {
    browserNote.textContent = `Error al generar el QR (${line}).`;
  } else if (line === "ERR:QR_AMOUNT_REQUIRED") {
    browserNote.textContent = "Ingresa un monto mayor a $0.00.";
  } else if (line === "READY") {
    setConnectionStatus(true, "ESP32 lista");
  } else if (line === "PONG") {
    setConnectionStatus(true, "ESP32 conectada");
  }
}

async function readSerial(port, reader) {
  const decoder = new TextDecoder();
  let buffer = "";

  try {
    while (true) {
      const { value, done } = await reader.read();
      if (done) break;

      buffer += decoder.decode(value, { stream: true });
      let newline;
      while ((newline = buffer.indexOf("\n")) !== -1) {
        handleSerialLine(buffer.slice(0, newline));
        buffer = buffer.slice(newline + 1);
      }

      if (buffer.length > 512) {
        logMessage("Se descartó una línea serial demasiado larga.", "error");
        buffer = "";
      }
    }
  } catch (error) {
    if (serialPort === port) {
      logMessage(`Error leyendo el puerto: ${error.message}`, "error");
    }
  } finally {
    reader.releaseLock();
    if (serialPort === port) {
      serialPort = null;
      serialReader = null;
      serialWriter = null;
      setConnectionStatus(false, "Desconectado");
      setScreenModeLabel("ÚLTIMA VISTA DEL ESP32");
      logMessage("El puerto serial se cerró.", "info");
    }
  }
}

async function connectSerial() {
  if (!("serial" in navigator)) {
    const message = "Web Serial no está disponible. Abre este sitio en Chrome o Edge desde localhost.";
    browserNote.textContent = message;
    logMessage(message, "error");
    return;
  }

  try {
    const port = await navigator.serial.requestPort();
    await port.open({ baudRate: 115200 });
    serialPort = port;
    if (!port.readable || !port.writable) {
      throw new Error("El puerto no abrió sus flujos de lectura y escritura.");
    }

    serialReader = port.readable.getReader();
    serialWriter = port.writable.getWriter();
    setConnectionStatus(true, "Conectada; esperando ESP32");
    setScreenModeLabel("SINCRONIZANDO");
    browserNote.textContent = "El sitio reflejará la vista confirmada por la ESP32.";
    logMessage("Puerto abierto a 115200 baudios.", "info");
    readTask = readSerial(port, serialReader);

    await new Promise(resolve => setTimeout(resolve, 1800));
    await serialWriter.write(new TextEncoder().encode("SYNC\nPING\n"));
    logMessage("TX  SYNC + PING", "send");
  } catch (error) {
    logMessage(`No se pudo conectar: ${error.message}`, "error");
    browserNote.textContent = error.message;
    await disconnectSerial();
  }
}

async function disconnectSerial() {
  const port = serialPort;
  const reader = serialReader;
  const writer = serialWriter;
  serialPort = null;
  serialReader = null;
  serialWriter = null;

  if (reader) {
    try {
      await reader.cancel();
    } catch (error) {
      logMessage(`No se pudo detener la lectura: ${error.message}`, "error");
    }
  }

  if (writer) {
    try {
      await writer.close();
    } catch (error) {
      logMessage(`No se pudo cerrar la escritura: ${error.message}`, "error");
    } finally {
      writer.releaseLock();
    }
  }

  if (readTask) {
    await readTask;
    readTask = null;
  }

  if (port) {
    try {
      await port.close();
    } catch (error) {
      logMessage(`No se pudo cerrar el puerto: ${error.message}`, "error");
    }
  }

  setConnectionStatus(false, "Desconectado");
  setScreenModeLabel(port ? "ÚLTIMA VISTA DEL ESP32" : "VISTA LOCAL");
  logMessage("Desconectada de la ESP32.", "info");
}

async function handleQrKey(key) {
  if (serialWriter) {
    try {
      await writeSerialCommand(`QR:KEY:${key}`);
    } catch (error) {
      logMessage(`No se pudo enviar la tecla QR: ${error.message}`, "error");
    }
    return;
  }

  qrAmountCents = applyQrKey(key);
  renderQrAmount();
}

async function handleQrBack() {
  if (serialWriter) {
    try {
      await writeSerialCommand("QR:BACK");
    } catch (error) {
      logMessage(`No se pudo regresar desde Cobro QR: ${error.message}`, "error");
    }
    return;
  }

  if (qrStage !== "ENTRY") {
    qrStage = "ENTRY";
    qrMatrix = null;
    renderQrStage();
  } else {
    showLocalScreen("HOME");
  }
}

connectButton.addEventListener("click", async () => {
  if (serialPort) {
    await disconnectSerial();
  } else {
    await connectSerial();
  }
});

homeButton.addEventListener("click", async () => {
  if (!serialWriter) showLocalScreen("HOME");
  try {
    await sendScreenCommand("HOME");
  } catch (error) {
    logMessage(`No se pudo enviar HOME: ${error.message}`, "error");
  }
});

appCards.forEach(card => {
  card.addEventListener("click", async () => {
    const { screen, title, description } = card.dataset;
    if (!serialWriter) showLocalScreen(screen, title, description);
    try {
      await sendScreenCommand(screen);
    } catch (error) {
      logMessage(`No se pudo enviar ${screen}: ${error.message}`, "error");
    }
  });
});

qrKeyButtons.forEach(button => {
  button.addEventListener("click", () => handleQrKey(button.dataset.qrKey));
});

qrBackButton.addEventListener("click", handleQrBack);
qrGenerateButton.addEventListener("click", generateQr);

clearLogButton.addEventListener("click", () => {
  serialLog.replaceChildren();
});

renderQrAmount();
renderQrStage();

if (!("serial" in navigator)) {
  connectButton.disabled = true;
  browserNote.textContent = "Para conectar por USB, usa Chrome o Edge y sirve esta carpeta en localhost.";
}
