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
