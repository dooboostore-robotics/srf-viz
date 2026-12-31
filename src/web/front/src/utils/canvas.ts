/** 빈 그림판을 놓인 자리의 크기로. 좌표는 CSS 픽셀. null = 안 보인다 */
export function clearCanvas(context: CanvasRenderingContext2D) {
  const { canvas } = context, { clientWidth: width, clientHeight: height } = canvas, ratio = window.devicePixelRatio || 1;
  if (!width || !height) return null;
  const across = Math.floor(width * ratio), down = Math.floor(height * ratio);
  if (canvas.width !== across || canvas.height !== down) Object.assign(canvas, { width: across, height: down });
  context.setTransform(ratio, 0, 0, ratio, 0, 0);
  context.clearRect(0, 0, width, height);
  return { width, height };
}
