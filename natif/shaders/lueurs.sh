// Lumières locales : explosions et flammes de bouche (effets.cpp choisit les deux plus fortes) ; phares des quatre véhicules les plus proches (rendu_vehicules.cpp). Le sol, les murs, les hommes, les armes et les tôles les reçoivent.
uniform vec4 u_lueur[4];    // par lumière : position et portée (m), couleur
uniform vec4 u_phares[8];   // par véhicule : milieu des phares et portée (m, 0 : éteint), axe et demi-écart des deux optiques (m)
vec3 lueurs(vec3 p, vec3 n) {
  vec3 o = vec3_splat(0.0);
  for (int i = 0; i < 2; ++i) { vec3 v = u_lueur[i * 2].xyz - p; float d = length(v), r = max(u_lueur[i * 2].w, 0.001), k = clamp(1.0 - d / r, 0.0, 1.0); o += u_lueur[i * 2 + 1].xyz * (k * k * (0.35 + 0.65 * max(dot(n, v / max(d, 0.001)), 0.0))); }
  for (int j = 0; j < 4; ++j) { vec4 q = u_phares[j * 2], a = u_phares[j * 2 + 1]; if (q.w < 0.5) continue; vec3 w = p - q.xyz; vec3 g = normalize(cross(vec3(0.0, 1.0, 0.0), a.xyz));
    for (int s = 0; s < 2; ++s) { vec3 v = w + g * (s == 0 ? a.w : -a.w); float d = max(length(v), 0.05); vec3 u = v / d; float c = dot(u, a.xyz), lat = dot(u, g), haut = u.y - a.y * c;
      float f = smoothstep(0.80, 0.985, c) * (0.35 + 0.65 * smoothstep(0.10, -0.02, haut)) * exp(-lat * lat * 5.0), k = clamp(1.0 - d / q.w, 0.0, 1.0); o += vec3(1.0, 0.90, 0.68) * (f * k * k * 1.5 / (1.0 + d * 0.035) * (0.30 + 0.70 * max(-dot(n, u), 0.0))); } }   // faisceau de code : large, coupé vers le haut
  return o;
}
// Ombres portées du soleil : deux carrés dans une même carte de profondeur (rendu_monde.cpp), près de l'œil puis au loin. 1 : au soleil.
SAMPLER2DSHADOW(s_ombres, 7);
uniform mat4 u_ombre[2]; uniform vec4 u_ombreP;   // demi-côté du carré proche et du lointain (m), texel de la carte, 0 : pas d'ombres
float ombre(vec3 p, vec3 n) {
  if (u_ombreP.w < 0.5) return 1.0;
  for (int i = 0; i < 2; ++i) {
    float t = 2.0 * (i == 0 ? u_ombreP.x : u_ombreP.y) * u_ombreP.z; vec3 q = mul(i == 0 ? u_ombre[0] : u_ombre[1], vec4(p + n * (0.012 + t * 1.6), 1.0)).xyz, b = abs(q - 0.5); float bord = max(b.x, b.y); if (bord > 0.495 || b.z > 0.5) continue;
    float o = 0.0; for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) o += shadow2D(s_ombres, vec3((q.x + float(i) + float(x) * u_ombreP.z) * 0.5, q.y + float(y) * u_ombreP.z, q.z - 0.00004 - t * 0.0012));
    return mix(o / 9.0, 1.0, i == 0 ? 0.0 : smoothstep(0.40, 0.495, bord)); }
  return 1.0;
}
