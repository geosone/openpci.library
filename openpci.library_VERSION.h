/*
 * $Id: openpci.library_VERSION.h,v 1.3 2005/03/25 20:00:00 titan Exp $
 */

#if defined(__SASC) || (defined(__GNUC__) && !defined(__MORPHOS__))
#define	VER		"2.1 68k"
#else
#define	VER		"2.1 MorphOS"
#endif
#define	DATE		"29.12.26"
#define	YEAR		"2009"
#define	VERSION		2
#define	REVISION	1
#define	VERS		"openpci.library " VER
#define	VSTRING	"openpci.library " VER " ( "DATE ") © " YEAR " by Benjamin VERNOUX (Titan)\r\n"
#define	VERSTAG	"$VER: openpci.library " VER" (" DATE ") © " YEAR " by Benjamin VERNOUX (Titan)"
