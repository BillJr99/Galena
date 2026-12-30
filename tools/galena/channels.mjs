// SPDX-License-Identifier: GPL-3.0-or-later
// The channel file rules for the page, taken from the shared MIT module rather than copied. One format
// ("radio-channels") and one set of rules means a CHIRP import opens in the page and a file written here is read
// by the shared reader, which a second hand-kept copy silently broke (claude's check for 8bc49c0).

import { MODES, POWER, check, parse, serialize } from "../../shared/channels/channels.mjs";

export { MODES, POWER };
export { txAllowed, US_2M_70CM } from "../../shared/channels/channels.mjs";

/// The names this module has always exported, now the shared rules under them.
export const checkChannels = check;
export const parseChannels = parse;
export const serializeChannels = serialize;
