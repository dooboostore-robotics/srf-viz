// 2D · 3D 위를 누르고 끄는 도구들 (목표 · 지금 자리 · 팔 손잡이). 누르기는 한 번에 하나: 화면이 둘이어도 먼저 잡은 쪽이 놓을 때까지 다른 쪽은 도구를 못 잡는다
export class Tools<Tool extends { active(): boolean }> {
  private tools: Tool[] = [];
  private held = false;

  /** 돌려주는 것을 부르면 뗀다 */
  add(tool: Tool) {
    this.tools.push(tool);
    return () => { this.tools = this.tools.filter((one) => one !== tool); };
  }

  /** 이 누르기를 받을 첫 도구를 잡는다. takes = 그 도구가 받겠다고 하나. 잡았으면 끝에 꼭 release */
  hold(takes: (tool: Tool) => boolean = () => true): Tool | undefined {
    if (this.held) return undefined;
    const tool = this.tools.find((one) => { try { return one.active?.() && takes(one); } catch (error) { console.error('tool', error); return false; } });
    this.held = tool !== undefined;
    return tool;
  }

  release() { this.held = false; }
}
