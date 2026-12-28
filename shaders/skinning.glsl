// Joint pair, fractional weight and material role share the third tint channel.
// Both passes must use the same posed transform, including the normals view.
uniform mat4 palette[13];
bool applySkin(inout mat4 modelMatrix, out int role) {
    if (instanced == 0 || (inst_cm.w != 24.0 && inst_cm.w != 25.0)) return false;
    int binding = int(tint.z);
    int a = (binding >> 4) & 15, b = binding & 15;
    modelMatrix *= palette[a] + (palette[b] - palette[a]) * fract(tint.z);
    role = binding >> 8;
    return true;
}
