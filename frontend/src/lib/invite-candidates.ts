/**
 * 招待の候補。氏名とメールは Actio の DB に無く、サーバーが返さないことがある (個人情報は Cernere が持つ)。
 */
export interface InviteCandidate {
  id: string;
  name?: string | null;
  email?: string | null;
}

/** 候補の見出し。氏名もメールも無ければ、招待する相手を見分けられるよう ID を出す。 */
export function candidateLabel(user: InviteCandidate): string {
  return user.name || user.email || user.id;
}

/** まだメンバーでない人のうち、氏名・メール・ID のどれかに検索の文字を含む人。 */
export function filterInviteCandidates<T extends InviteCandidate>(users: T[], memberIds: ReadonlySet<string>, search: string): T[] {
  const wanted = search.trim().toLowerCase();
  return users.filter((user) => !memberIds.has(user.id)
    && [user.name, user.email, user.id].some((value) => value?.toLowerCase().includes(wanted)));
}
