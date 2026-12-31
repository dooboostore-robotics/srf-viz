// 듣는 곳들. 하나가 잘못되어도 다른 곳은 듣는다
export class Listeners<Args extends unknown[]> {
  private readonly all = new Set<(...args: Args) => void>();

  /** 돌려주는 것: 그만 듣기 */
  add(listener: (...args: Args) => void) {
    this.all.add(listener);
    return () => { this.all.delete(listener); };
  }

  tell(...args: Args) {
    for (const listener of this.all) {
      try { listener(...args); } catch (error) { console.error(error); }
    }
  }
}
