# what configure would put in the headers
s/@NCURSES_MAJOR@/6/g
s/@NCURSES_MINOR@/6/g
s/@NCURSES_PATCH@/20251230/g
s/@NCURSES_MOUSE_VERSION@/2/g
s/@NCURSES_CONST@/const/g
s/@NCURSES_INLINE@/inline/g
s/@NCURSES_SIZE_T@/short/g
s/@NCURSES_OSPEED@/short/g
s/@NCURSES_SBOOL@/char/g
s/@NCURSES_TPARM_ARG@/intptr_t/g
s/@NCURSES_CH_T@/cchar_t/g
s/@NCURSES_CCHARW_MAX@/5/g
s/@NCURSES_WRAP_PREFIX@/_nc_/g
s/@GENERATED_EXT_FUNCS@/generated/g
s/@cf_cv_typeof_chtype@/uint32_t/g
s/@cf_cv_typeof_mmask_t@/uint32_t/g
s/@cf_cv_type_of_bool@/unsigned char/g
s/@cf_cv_1UL@/1U/g
s/@USE_CXX_BOOL@/defined(__cplusplus)/g
# all that's left is on or off. These are on
s/@HAVE_STDINT_H@/1/g
s/@HAVE_TERMIOS_H@/1/g
s/@HAVE_TCGETATTR@/1/g
s/@HAVE_VSSCANF@/1/g
s/@USE_STDBOOL_H@/1/g
s/@NEED_WCHAR_H@/1/g
s/@NCURSES_OPAQUE[A-Z_]*@/1/g
s/@NCURSES_EXT_FUNCS@/1/g
s/@NCURSES_EXT_COLORS@/1/g
s/@NCURSES_SP_FUNCS@/1/g
s/@NCURSES_INTEROP_FUNCS@/1/g
s/@NCURSES_TPARM_VARARGS@/1/g
s/@NCURSES_WCWIDTH_GRAPHICS@/1/g
s/@NCURSES_USE_DATABASE@/1/g
s/@NCURSES_XNAMES@/1/g
s/@cf_cv_enable_sigwinch@/1/g
s/@[A-Za-z_0-9]*@/0/g
