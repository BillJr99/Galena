// SPDX-License-Identifier: GPL-3.0-or-later
// The backup manifest rules for the two pages, taken from the shared MIT module rather than copied: dm32-backup.html
// writes a manifest next to its backup and flasher-template.html checks one before the first byte is written, so the
// writer and the checker must agree on one shape.

import { FORMAT, VERSION, BACKUP_SIZES, serialize, parse, verify } from "../../shared/backup/manifest.mjs";

export { FORMAT, VERSION, BACKUP_SIZES };

/// The names these modules export, now the shared rules under them.
export const serializeManifest = serialize;
export const parseManifest = parse;
export const verifyManifest = verify;
