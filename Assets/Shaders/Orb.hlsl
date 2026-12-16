// El orbe de una luz que el agujero negro se traga: una bola sin sombreado del
// color de la luz (el `SHADING_MODE_UNSHADED` del original). Sin sombreado
// porque es una LUZ: en la sala a oscuras del climax, una bola iluminada por la
// sala se veria negra.
//
//   UserParams[1]  rgb color

float4 PSMain(PSInput input) : SV_TARGET {
    return float4(UserParams[1].rgb, 1.0);
}
