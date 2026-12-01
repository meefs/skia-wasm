import { source } from '@/lib/source';
import {
  DocsBody,
  DocsDescription,
  DocsPage,
  DocsTitle,
  MarkdownCopyButton,
  ViewOptionsPopover,
} from 'fumadocs-ui/layouts/docs/page';
import { notFound } from 'next/navigation';
import { getMDXComponents } from '@/components/mdx';
import type { Metadata } from 'next';
import { createRelativeLink } from 'fumadocs-ui/mdx';
import { basePath, firstDocRoute, getPageImageUrl, gitConfig, githubUrl } from '@/lib/shared';

// /docs has no page of its own: it sends readers to the first guide. The site
// is a static export, where redirect() only works once the JavaScript runs,
// so docs/index.html carries a meta refresh (React hoists it into the head).
const isDocsRoot = (slug: string[] | undefined) => !slug || slug.length === 0;

function DocsRoot() {
  const target = `${basePath}${firstDocRoute}/`;
  return (
    <DocsPage>
      <meta httpEquiv="refresh" content={`0; url=${target}`} />
      <DocsBody>
        <p>
          <a href={target}>Getting started</a>
        </p>
      </DocsBody>
    </DocsPage>
  );
}

export default async function Page(props: PageProps<'/docs/[[...slug]]'>) {
  const params = await props.params;
  if (isDocsRoot(params.slug)) return <DocsRoot />;
  const page = source.getPage(params.slug);
  if (!page) notFound();

  const MDX = page.data.body;
  const markdownUrl = `${basePath}/llms.mdx${page.url}.md`;

  return (
    <DocsPage toc={page.data.toc} full={page.data.full}>
      <DocsTitle>{page.data.title}</DocsTitle>
      <DocsDescription className="mb-0">{page.data.description}</DocsDescription>
      <div className="flex flex-row gap-2 items-center border-b pb-6">
        <MarkdownCopyButton markdownUrl={markdownUrl} />
        <ViewOptionsPopover
          markdownUrl={markdownUrl}
          githubUrl={`${githubUrl}/blob/${gitConfig.branch}/${gitConfig.directory}/content/docs/${encodeURI(page.path)}`}
        />
      </div>
      <DocsBody>
        <MDX
          components={getMDXComponents({
            // this allows you to link to other pages with relative file paths
            a: createRelativeLink(source, page),
          })}
        />
      </DocsBody>
    </DocsPage>
  );
}

export async function generateStaticParams() {
  return [{ slug: [] }, ...source.generateParams()];
}

export async function generateMetadata(props: PageProps<'/docs/[[...slug]]'>): Promise<Metadata> {
  const params = await props.params;
  if (isDocsRoot(params.slug)) return {};
  const page = source.getPage(params.slug);
  if (!page) notFound();

  return {
    title: page.data.title,
    description: page.data.description,
    openGraph: {
      images: `${basePath}${getPageImageUrl(page).url}`,
    },
  };
}
