/* jsr_menu.c -- title-menu tweaks for the A30 port. */
#include <stdint.h>
#include <string.h>

#include "a30.h"

/* MainMenu::MainMenu() adds action 10 ("More Games") only when the language
 * byte is not 2.  At 0x272224 it is:
 *     2b02    cmp r3, #2
 *     d007    beq 0x272238      (skip the add)
 * Make that branch unconditional, so the vendor item is never inserted. */
#define MENU_ADD_MORE_GAMES 0x272224u
#define MENU_MORE_GAMES_BRANCH 0x272226u

int jsr_menu_remove_more_games(so_module *module) {
  static const uint8_t prefix[] = {0x02, 0x2b, 0x07, 0xd0};
  if (!module || module->state != SO_STAGED ||
      MENU_ADD_MORE_GAMES + 4 > module->load_size ||
      memcmp((uint8_t *)module->load_base + MENU_ADD_MORE_GAMES, prefix,
             sizeof prefix) != 0)
    return 0;

  /* b.n 0x272238: e007 (little-endian 07 e0). */
  uint16_t branch = 0xe007;
  memcpy((uint8_t *)module->load_base + MENU_MORE_GAMES_BRANCH, &branch,
         sizeof branch);
  __builtin___clear_cache(
      (char *)module->load_base + MENU_MORE_GAMES_BRANCH,
      (char *)module->load_base + MENU_MORE_GAMES_BRANCH + sizeof branch);
  jsr_log("[menu] removed the More Games item");
  return 1;
}
