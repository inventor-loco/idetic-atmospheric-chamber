// Fragmento para /home/iotlab/.node-red/settings.js
// Alineado con la Figura 1 de Guia_Bloque_II.pdf (CURSO-IOT, Bloque II):
// Node-RED solo en localhost y panel FlowFuse en /dashboard/laboratorio.
//
// Tras editar, reinicie: sudo systemctl restart nodered.service
// Editor (por túnel SSH): http://127.0.0.1:1880/editor
// Panel:                   http://127.0.0.1:1880/dashboard/laboratorio

module.exports = {
    // El resto de propiedades del settings.js generado por el script oficial
    // se conservan. Integre estas dos en el fichero existente:

    uiHost: "127.0.0.1",
    httpAdminRoot: "/editor",

    // Si el fichero ya define uiHost o httpAdminRoot, sustituya esos valores
    // en lugar de duplicar la clave.
};
