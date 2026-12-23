// Lumières brèves : explosions et flammes de bouche éclairent le sol, les murs, les hommes et les armes. effets.cpp choisit les deux plus fortes.
uniform vec4 u_lueur[4];   // par lumière : position et portée (m), couleur
vec3 lueurs(vec3 p, vec3 n) {
  vec3 o = vec3_splat(0.0);
  for (int i = 0; i < 2; ++i) { vec3 v = u_lueur[i * 2].xyz - p; float d = length(v), r = max(u_lueur[i * 2].w, 0.001), k = clamp(1.0 - d / r, 0.0, 1.0); o += u_lueur[i * 2 + 1].xyz * (k * k * (0.35 + 0.65 * max(dot(n, v / max(d, 0.001)), 0.0))); }
  return o;
}
