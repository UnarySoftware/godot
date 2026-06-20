#pragma once

static const char *FALLBACK_SHADER_CODE = R"(
shader_type spatial;
render_mode unshaded;

const float SINE_MIN = 0.1;
const float SINE_MAX = 0.5;
const float SINE_PERIOD = 0.5;
const vec3 BASE_COLOR = vec3(1.0, 0.0, 0.0);

void fragment() {
    float freq = (2.0 * PI) / SINE_PERIOD;
    float t = sin(TIME * freq) * 0.5 + 0.5;
    float illum = mix(SINE_MIN, SINE_MAX, t);
	float rim = clamp(dot(NORMAL, VIEW), 0.0, 1.0);
	ALBEDO = BASE_COLOR * illum * vec3(rim);
}
)";
