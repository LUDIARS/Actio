type Input = { fromTeamId: string; toTeamId: string; apply: boolean };
type Result = { fromTeamId: string; toTeamId: string; dryRun: boolean; transferId: string | null;
  sprintIds: string[]; taskIds: string[]; groupIds: string[] };

export default {
  post(result: Result, _database: unknown, input: Input): true | string {
    if (result.fromTeamId !== input.fromTeamId || result.toTeamId !== input.toTeamId || result.dryRun === input.apply)
      return "the report must reflect the requested teams and mode";
    if ([result.sprintIds, result.taskIds, result.groupIds].some(ids => ids.length !== new Set(ids).size))
      return "a transferred id must occur once per entity kind";
    return (result.transferId !== null) === (input.apply && result.sprintIds.length > 0)
      || "only a committed non-empty transfer may produce a receipt";
  },
};
