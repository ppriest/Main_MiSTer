// Virtua Fighter 4 FT's options on the OSD: see vf4_options.cpp
void vf4_options_confstr(char *confstr, int max);
void vf4_options_load();
void vf4_options_poll();
int vf4_options_changed(int page);	// what the page of the cards shows has changed since it was drawn
void vf4_options_trigger(const char *opt);	// a T or R line chosen
int vf4_options_line(int page, int line);	// before a page is drawn: the line to be at
void vf4_options_draw(int page);	// over the page's lines: the QR code to log in with
int vf4_options_back(int page);		// 1: out of the QR code's page, and the page stays
