# Plan

1.0.0, 2.0.0 and 3.0.0 come out one after the other, and each has one big new feature. Repairs, checks and pages like this one come out with small numbers. The target is 7 January 2027. A version waits until its tests, a full check without a find and the test that it leaves repositories alone have passed with the new code. If the time is too short, [status.md](status.md) says how far it is.

## 1.0.0: split

The most common answer of the tool is no, and until now a no ended there. The person who gets it has a move with a few edits in it and has to take them apart by hand. `rsmovedonly split` does that and writes two patches.

### Is there a tool that does this already?

Looked for on 31 December 2026, with a web search and no more than that. What came up:

- Tools that split a commit by hand, in a text interface or in an editor. The person decides for every hunk, and nothing says whether a part is a pure move.
- Tools that split a commit by file or by hunk on their own. A moved and edited function is a removed hunk and an added one, and such a tool can put them into two parts but cannot make the state between them, because that text is in neither side.
- Tools that sort the hunks of a big change into topics, some with a language model, which needs a service or a key. One of them promises that the parts give the same files at the end, which is worth having, and `split` checks that too. None says that one part has only moved code. The page of the closest one could not be read in full, only what the search showed of it.
- Tools that color or fold moved code in a diff. They show it and write no patches.
- Tools that move functions into new files and make a commit of that. They make the move, they do not find it in a change that is there.

None of them gives a first part that is proven to be a pure move of C or C++ code. That proof is what this tool has already.

### What is in new files

`src/split.*` finds the state between the patches, `src/split_command.*` is the command, `src/stop.*` removes what is there when somebody stops the program. `tests/split.cpp`, `tests/split.cmake` and `tests/stop.sh` test them. `src/main.cpp` only lends its answer.

### Left out

- Code that goes to another place in the same file. The comparison does not count it as moved.
- An `#if` that has to go along with the code. When the code stood under an `#if` and does not any more, its move is given up.
- Writing commits. `git apply` does that, and the tool stays one that only reads.

## 2.0.0: answers before the commit

The tool compares two commits. Somebody who is about to commit a move has to commit it first, ask, and then repair the commit. 2.0.0 answers for what is there now:

- `rsmovedonly --staged` for what the next commit would have, and `rsmovedonly --worktree` for the files as they are, with new C and C++ files that git does not know yet. `split --staged` takes the next commit apart before it exists.
- Two folders without git, for code that comes as an archive.

Here the answer is cheapest to use, because nothing has been published yet, and a hook before the commit can ask for it.

### The other candidate: fixes that a merge loses

One branch moves a function to another file, the other one repairs it at its old place. Whoever merges the two solves the conflict by hand, and the repair can get lost without a word. A command that finds this was the other idea for 2.0.0. It needs that this happens often enough, so we counted first, on 31 December 2026:

| | |
|---|---|
| Merges with two parents, neither of them the common ancestor, drawn at random from 47 projects | 2,281 |
| C or C++ changed on both sides | 1,590 |
| A function moved to another file on one side and was changed on the other | 7 |
| The merge has the version without the change, for at least one function | 3 |
| Read by hand, a repair is really missing | 1 |

In one of the other two the branch with the move had the repair already, and in the last one the two branches had been written apart for a long time and the merge took one of them on purpose. The one that was real came back later in the same project.

The count sees functions with a body of more than 12 tokens whose name, class and number of parameters stay the same, and of which 70 % is still there after the move. Changes that were put on top of each other without a merge do not show up at all, so the true number is higher. Still, a command that says something in one of 2,000 merges is not a reason for a new first number. Before the commit, everybody who uses the tool can ask it every day.

Also put behind it: a page with the moved code folded away, which tells nothing that `2-rest.patch` does not, a whole branch commit by commit, which a loop in a shell can do, and other languages, which need a second reader and all the rounds of the field test again.

## 3.0.0

Not chosen yet. Its reason goes here before the work starts.
