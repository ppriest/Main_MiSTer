// Virtua Fighter 4 FT's options on the OSD: see vf4_options.cpp
void vf4_options_confstr(char *confstr, int max);
void vf4_options_load();
void vf4_options_poll();
int vf4_options_changed(int page);	// what the page of the cards shows has changed since it was drawn
void vf4_options_trigger(const char *opt);	// a T or R line chosen
