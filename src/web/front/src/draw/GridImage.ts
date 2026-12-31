import type { Messages } from '../utils/messages.ts';

export type OccupancyGrid = Messages[8];
/** the picture of a grid, one pixel a cell. Nothing = not to be drawn */
export type GridImage = (grid: OccupancyGrid) => CanvasImageSource | null | undefined;
