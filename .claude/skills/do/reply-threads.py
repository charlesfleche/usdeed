#!/usr/bin/env python3
"""Answer inline review comments of the user, each one in its thread.

Usage: reply-threads.py <pr> <<'EOT'
[{"id": <id of the inline comment>, "body": "<Markdown>"}, ...]
EOT

All the replies are in one review: the user gets one notification. The marker in
the body of the review tells the webhook that Claude wrote it. A reply without its
own review makes GitHub submit one with an empty body, which starts a session.
"""

import json
import subprocess
import sys

REPO = "charlesfleche/usdeed"
THREADS = """query ($owner: String!, $name: String!, $pr: Int!, $endCursor: String) {
  repository(owner: $owner, name: $name) { pullRequest(number: $pr) {
    id
    reviewThreads(first: 100, after: $endCursor) {
      pageInfo { hasNextPage endCursor }
      nodes { id comments(first: 100) { nodes { databaseId } } }
    }
  } }
}"""
START = """mutation ($pr: ID!, $body: String!) {
  addPullRequestReview(input: {pullRequestId: $pr, body: $body}) {
    pullRequestReview { id }
  }
}"""
REPLY = """mutation ($review: ID!, $thread: ID!, $body: String!) {
  addPullRequestReviewThreadReply(input: {pullRequestReviewId: $review,
      pullRequestReviewThreadId: $thread, body: $body}) {
    comment { id }
  }
}"""
SUBMIT = """mutation ($review: ID!) {
  submitPullRequestReview(input: {pullRequestReviewId: $review, event: COMMENT}) {
    pullRequestReview { url }
  }
}"""
DELETE = """mutation ($review: ID!) {
  deletePullRequestReview(input: {pullRequestReviewId: $review}) {
    pullRequestReview { id }
  }
}"""


def graphql(query, **variables):
    request = json.dumps({"query": query, "variables": variables})
    result = subprocess.run(["gh", "api", "graphql", "--input", "-"], input=request,
                            check=True, stdout=subprocess.PIPE, text=True)
    return json.loads(result.stdout)["data"]


def find_threads(number):
    """The node id of the pull request, and the thread of each inline comment."""
    owner, name = REPO.split("/")
    threads, cursor = {}, None
    while True:
        pr = graphql(THREADS, owner=owner, name=name, pr=number,
                     endCursor=cursor)["repository"]["pullRequest"]
        for thread in pr["reviewThreads"]["nodes"]:
            for comment in thread["comments"]["nodes"]:
                threads[comment["databaseId"]] = thread["id"]
        page = pr["reviewThreads"]["pageInfo"]
        if not page["hasNextPage"]:
            return pr["id"], threads
        cursor = page["endCursor"]


def main():
    if len(sys.argv) != 2 or not sys.argv[1].isdecimal():
        sys.exit("usage: reply-threads.py <pr> < <replies in JSON>")
    replies = json.load(sys.stdin)
    if not replies or not all(reply["body"].strip() for reply in replies):
        sys.exit("reply-threads.py: give at least one reply, and no empty body")
    pr, threads = find_threads(int(sys.argv[1]))
    unknown = [reply["id"] for reply in replies if reply["id"] not in threads]
    if unknown:
        sys.exit(f"reply-threads.py: not inline comments of the pull request: {unknown}")

    # Nobody else sees the review before SUBMIT, so a failure posts nothing.
    review = graphql(START, pr=pr, body="<!-- claude:reply -->\nThe answers are in the threads."
                     )["addPullRequestReview"]["pullRequestReview"]["id"]
    try:
        for reply in replies:
            graphql(REPLY, review=review, thread=threads[reply["id"]],
                    body=f"<!-- claude:reply {reply['id']} -->\n{reply['body']}")
        done = graphql(SUBMIT, review=review)
    except BaseException:
        graphql(DELETE, review=review)
        raise
    print(done["submitPullRequestReview"]["pullRequestReview"]["url"])


if __name__ == "__main__":
    main()
