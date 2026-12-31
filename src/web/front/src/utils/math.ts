export const clamp = (value: number, min: number, max: number) => Math.max(min, Math.min(max, value));
/** 주소에 적을 만큼만 */
export const round = (value: number) => +value.toFixed(3);
