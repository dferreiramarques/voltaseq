const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('voltaDesktop', {
  prompt: (message, value) => ipcRenderer.sendSync('prompt', String(message ?? ''), value == null ? '' : String(value)),
  promptReply: value => ipcRenderer.send('prompt-reply', value),
});
