# ffn-to-ttf: turns one of the game's FNTF fonts (data/fonts/*.ffn) into a
# TrueType file, from the player's own copy of the game. ReTricky does not use
# or include such a file: the letters belong to the game.

add_executable(ffn-to-ttf ffn_to_ttf.cpp game_font.cpp)
retricky_set_warnings(ffn-to-ttf)
