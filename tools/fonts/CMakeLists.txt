# ffn-to-ttf: turns one of the game's FNTF fonts (data/fonts/*.ffn) into a
# TrueType file. Used once to make assets/fonts/menu-font.ttf, the launcher's
# settings font; kept so that file can be made again.

add_executable(ffn-to-ttf ffn_to_ttf.cpp game_font.cpp)
retricky_set_warnings(ffn-to-ttf)
